#include "MetricsCollector.hpp"
#include "Logger.hpp"

#include <thread>
#include <atomic>
#include <chrono>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <map>
#include <sys/statvfs.h>

#if defined(__QNX__)
#  include <sys/procfs.h>
#  include <sys/resource.h>
#  include <dirent.h>
#endif

namespace obs {

namespace {

/// Reads /proc-based metrics on Linux.
class LinuxMetricsCollector final : public MetricsCollector {
public:
    explicit LinuxMetricsCollector(const Config& cfg) : cfg_(cfg) {}

    void start(MetricsCallback callback) override {
        running_ = true;
        thread_  = std::thread([this, callback]() {
            Logger::info("MetricsCollector") << "started (Linux), interval "
                << cfg_.metrics.intervalMs << " ms";
            while (running_) {
                try {
                    callback(collect());
                } catch (const std::exception& ex) {
                    Logger::warn("MetricsCollector") << "collection error: " << ex.what();
                }
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(cfg_.metrics.intervalMs));
            }
        });
    }

    void stop() override {
        running_ = false;
        if (thread_.joinable()) thread_.join();
        Logger::info("MetricsCollector") << "stopped";
    }

private:
    SystemSnapshot collect() {
        SystemSnapshot snap;
        snap.timestampNs = nowNs();

        collectUptime(snap);
        if (cfg_.metrics.collectCpu)       collectCpu(snap);
        if (cfg_.metrics.collectMemory)    collectMemory(snap);
        if (cfg_.metrics.collectDisk)      collectDisk(snap);
        if (cfg_.metrics.collectProcesses) collectProcesses(snap);

        return snap;
    }

    // Uptime
    void collectUptime(SystemSnapshot& snap) {
        std::ifstream f("/proc/uptime");
        if (!f.is_open()) return;
        double up = 0.0;
        f >> up;
        snap.uptimeSec = static_cast<long>(up);
    }

    // CPU
    void collectCpu(SystemSnapshot& snap) {
        std::ifstream f("/proc/stat");
        if (!f.is_open()) return;

        std::string line;
        std::getline(f, line);   // first line: "cpu  ..."

        unsigned long user, nice, system, idle, iowait, irq, softirq, steal;
        std::sscanf(line.c_str(), "cpu %lu %lu %lu %lu %lu %lu %lu %lu",
                    &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal);

        unsigned long totalIdle   = idle + iowait;
        unsigned long totalActive = user + nice + system + irq + softirq + steal;
        unsigned long total       = totalIdle + totalActive;

        if (prevCpuTotal_ > 0 && total > prevCpuTotal_) {
            unsigned long deltaTotal  = total     - prevCpuTotal_;
            unsigned long deltaIdle   = totalIdle - prevCpuIdle_;
            float raw = 100.0f * (1.0f - static_cast<float>(deltaIdle)
                                        / static_cast<float>(deltaTotal));
            snap.cpuUsagePercent = std::max(0.0f, std::min(100.0f, raw));
            lastCpuDelta_ = deltaTotal;
        }
        prevCpuTotal_ = total;
        prevCpuIdle_  = totalIdle;

        // Core count
        snap.cpuCoreCount = 0;
        while (std::getline(f, line)) {
            if (line.rfind("cpu", 0) == 0 && line.size() > 3 && std::isdigit(line[3]))
                ++snap.cpuCoreCount;
        }
    }

    // Memory
    void collectMemory(SystemSnapshot& snap) {
        std::ifstream f("/proc/meminfo");
        if (!f.is_open()) return;

        std::string key;
        long        value;
        std::string unit;

        while (f >> key >> value) {
            std::getline(f, unit);  // consume "kB\n"
            if      (key == "MemTotal:")     snap.memTotalKb     = value;
            else if (key == "MemAvailable:") snap.memAvailableKb = value;
        }
        snap.memUsedKb = snap.memTotalKb - snap.memAvailableKb;
    }

    // Disk (root filesystem)
    void collectDisk(SystemSnapshot& snap) {
        struct statvfs st{};
        if (::statvfs("/", &st) != 0) return;

        unsigned long blockSize   = st.f_frsize;
        snap.diskTotalKb          = static_cast<long>(st.f_blocks * blockSize / 1024);
        snap.diskAvailableKb      = static_cast<long>(st.f_bavail * blockSize / 1024);
        snap.diskUsedKb           = snap.diskTotalKb - snap.diskAvailableKb;
    }

    // Per-process (RSS memory + CPU %)
    void collectProcesses(SystemSnapshot& snap) {
        namespace fs = std::filesystem;
        std::map<int, unsigned long> newProcJiffies;

        for (const auto& entry : fs::directory_iterator("/proc")) {
            const auto& fname = entry.path().filename().string();
            if (!std::all_of(fname.begin(), fname.end(), ::isdigit)) continue;

            int pid = std::stoi(fname);
            ProcessInfo info;
            info.pid = pid;

            std::ifstream commFile(entry.path() / "comm");
            if (!commFile.is_open()) continue;
            std::getline(commFile, info.name);

            if (!processAllowed(info.name)) continue;

            // RSS memory
            std::ifstream statm(entry.path() / "statm");
            if (statm.is_open()) {
                long pages, rss;
                statm >> pages >> rss;
                info.memRssKb = rss * 4;
            }

            // State + CPU jiffies from /proc/[pid]/stat
            std::ifstream statFile(entry.path() / "stat");
            if (statFile.is_open()) {
                std::string statLine;
                std::getline(statFile, statLine);
                auto rp = statLine.rfind(')');
                if (rp != std::string::npos && rp + 2 < statLine.size()) {
                    std::istringstream ss(statLine.substr(rp + 2));
                    char sc; long sl; unsigned long ul, utime = 0, stime = 0;
                    ss >> sc;
                    // skip: ppid pgrp session tty_nr tpgid (5 signed)
                    for (int i = 0; i < 5; ++i) ss >> sl;
                    // skip: flags minflt cminflt majflt cmajflt (5 unsigned)
                    for (int i = 0; i < 5; ++i) ss >> ul;
                    ss >> utime >> stime;

                    switch (sc) {
                        case 'R': info.state = "running";  break;
                        case 'S': info.state = "sleeping"; break;
                        case 'D': info.state = "waiting";  break;
                        case 'Z': info.state = "zombie";   break;
                        case 'T': info.state = "stopped";  break;
                        default:  info.state = "unknown";  break;
                    }

                    unsigned long jiffies = utime + stime;
                    newProcJiffies[pid] = jiffies;

                    // CPU % relative to one core (top-style: 100% = 1 full core)
                    if (lastCpuDelta_ > 0 && snap.cpuCoreCount > 0
                            && prevProcJiffies_.count(pid)) {
                        unsigned long prev  = prevProcJiffies_.at(pid);
                        unsigned long delta = (jiffies >= prev) ? (jiffies - prev) : 0;
                        float raw = 100.0f * static_cast<float>(snap.cpuCoreCount)
                                           * static_cast<float>(delta)
                                           / static_cast<float>(lastCpuDelta_);
                        info.cpuPercent = std::max(0.0f, std::min(100.0f, raw));
                    }
                }
            }

            snap.processes.push_back(std::move(info));
        }

        prevProcJiffies_ = std::move(newProcJiffies);

        // Sort by CPU % descending, then by RSS
        std::sort(snap.processes.begin(), snap.processes.end(),
            [](const ProcessInfo& a, const ProcessInfo& b) {
                if (a.cpuPercent != b.cpuPercent) return a.cpuPercent > b.cpuPercent;
                return a.memRssKb > b.memRssKb;
            });
    }

    static std::string nowNs() {
        using namespace std::chrono;
        auto ns = duration_cast<nanoseconds>(
            system_clock::now().time_since_epoch()).count();
        return std::to_string(ns);
    }

    /// Returns true when the process should be collected.
    /// Always true when processFilter is empty (collect all).
    bool processAllowed(const std::string& name) const {
        if (cfg_.processFilter.empty()) return true;
        for (const auto& f : cfg_.processFilter)
            if (f == name) return true;
        return false;
    }

    Config            cfg_;
    unsigned long     prevCpuTotal_{0};
    unsigned long     prevCpuIdle_{0};
    unsigned long     lastCpuDelta_{0};
    std::map<int, unsigned long> prevProcJiffies_;
    std::atomic<bool> running_{false};
    std::thread       thread_;
};

/// QNX-specific metrics using /proc/<pid>/as and devctl.
#if defined(__QNX__)
class QnxMetricsCollector final : public MetricsCollector {
public:
    explicit QnxMetricsCollector(const Config& cfg) : cfg_(cfg) {}

    void start(MetricsCallback callback) override {
        running_ = true;
        thread_  = std::thread([this, callback]() {
            Logger::info("MetricsCollector") << "started (QNX), interval "
                << cfg_.metrics.intervalMs << " ms";
            while (running_) {
                try { callback(collect()); }
                catch (const std::exception& ex) {
                    Logger::warn("MetricsCollector") << ex.what();
                }
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(cfg_.metrics.intervalMs));
            }
        });
    }

    void stop() override {
        running_ = false;
        if (thread_.joinable()) thread_.join();
    }

private:
    SystemSnapshot collect() {
        SystemSnapshot snap;
        snap.timestampNs = nowNs();

        if (cfg_.metrics.collectMemory) collectMemory(snap);
        if (cfg_.metrics.collectDisk)   collectDisk(snap);
        if (cfg_.metrics.collectProcesses) collectProcesses(snap);

        return snap;
    }

    void collectMemory(SystemSnapshot& snap) {
        std::ifstream f("/proc/vm/stats");
        if (!f.is_open()) return;
        // QNX /proc/vm/stats format varies; parse key=value pairs
        std::string line;
        while (std::getline(f, line)) {
            long val = 0;
            if (line.find("totalmem") != std::string::npos) {
                std::sscanf(line.c_str(), "%*s %ld", &val);
                snap.memTotalKb = val / 1024;
            } else if (line.find("freemem") != std::string::npos) {
                std::sscanf(line.c_str(), "%*s %ld", &val);
                snap.memAvailableKb = val / 1024;
            }
        }
        snap.memUsedKb = snap.memTotalKb - snap.memAvailableKb;
    }

    void collectDisk(SystemSnapshot& snap) {
        struct statvfs st{};
        if (::statvfs("/", &st) == 0) {
            unsigned long bs  = st.f_frsize;
            snap.diskTotalKb     = static_cast<long>(st.f_blocks * bs / 1024);
            snap.diskAvailableKb = static_cast<long>(st.f_bavail * bs / 1024);
            snap.diskUsedKb      = snap.diskTotalKb - snap.diskAvailableKb;
        }
    }

    void collectProcesses(SystemSnapshot& snap) {
        DIR* dir = ::opendir("/proc");
        if (!dir) return;

        struct dirent* ent;
        while ((ent = ::readdir(dir)) != nullptr) {
            if (!std::all_of(ent->d_name,
                             ent->d_name + std::strlen(ent->d_name), ::isdigit))
                continue;

            int pid = std::atoi(ent->d_name);
            std::string exasPath = "/proc/" + std::to_string(pid) + "/exefile";
            std::ifstream exef(exasPath);
            std::string procName;
            if (exef.is_open()) std::getline(exef, procName);
            // Strip path prefix
            auto sl = procName.rfind('/');
            if (sl != std::string::npos) procName = procName.substr(sl + 1);

            // Apply optional process filter (empty = collect all)
            if (!processAllowed(procName)) continue;

            ProcessInfo info;
            info.pid  = pid;
            info.name = procName;
            snap.processes.push_back(std::move(info));
        }
        ::closedir(dir);
    }

    bool processAllowed(const std::string& name) const {
        if (cfg_.processFilter.empty()) return true;
        for (const auto& f : cfg_.processFilter)
            if (f == name) return true;
        return false;
    }

    static std::string nowNs() {
        using namespace std::chrono;
        return std::to_string(
            duration_cast<nanoseconds>(
                system_clock::now().time_since_epoch()).count());
    }

    Config            cfg_;
    std::atomic<bool> running_{false};
    std::thread       thread_;
};
#endif // __QNX__

} // anonymous namespace

// Factory
std::unique_ptr<MetricsCollector> MetricsCollector::create(const Config& cfg) {
#if defined(__QNX__)
    return std::make_unique<QnxMetricsCollector>(cfg);
#else
    return std::make_unique<LinuxMetricsCollector>(cfg);
#endif
}

} // namespace obs
