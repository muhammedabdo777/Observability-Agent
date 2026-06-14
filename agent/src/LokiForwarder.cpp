#include "LokiForwarder.hpp"
#include "Logger.hpp"
#include <nlohmann/json.hpp>
#include <httplib.h>

#include <map>
#include <sstream>

using json = nlohmann::json;

namespace obs {

LokiForwarder::LokiForwarder(const Config& cfg) : mCfg(cfg) {}

LokiForwarder::~LokiForwarder() { stop(); }

auto LokiForwarder::pushLog(LogEntry entry) -> void {
    {
        std::lock_guard<std::mutex> lock(mBufferMutex);
        mLogBuffer.push_back(std::move(entry));
    }
    mFlushCv.notify_one();
}

auto LokiForwarder::pushMetrics(SystemSnapshot snapshot) -> void {
    {
        std::lock_guard<std::mutex> lock(mBufferMutex);
        mMetricsBuffer.push_back(std::move(snapshot));
    }
    mFlushCv.notify_one();
}

auto LokiForwarder::start() -> void {
    mRunning     = true;
    mFlushThread = std::thread(&LokiForwarder::flushLoop, this);
    Logger::info("LokiForwarder")
        << "started — forwarding to "
        << mCfg.loki.host << ":" << mCfg.loki.port;
}

auto LokiForwarder::stop() -> void {
    if (!mRunning) return;
    mRunning = false;
    mFlushCv.notify_all();
    if (mFlushThread.joinable()) mFlushThread.join();
    Logger::info("LokiForwarder") << "stopped";
}

auto LokiForwarder::buildLogPayload(
    const std::vector<LogEntry>& batch) const -> std::string
{
    // Group lines by app label so each app gets its own Loki stream
    std::map<std::string, std::vector<const LogEntry*>> byApp;
    for (const auto& e : batch) byApp[e.appLabel].push_back(&e);

    json streams = json::array();
    for (const auto& [app, entries] : byApp) {
        json streamLabels = {
            {"job",      "obs-agent"},
            {"host",     mCfg.labels.host},
            {"env",      mCfg.labels.env},
            {"platform", mCfg.labels.platform},
            {"app",      app}
        };
        json values = json::array();
        for (const auto* e : entries) {
            // Prefix the process name when available so it shows up in plain grep
            std::string msg = e->message;
            if (!e->processName.empty())
                msg = "[" + e->processName + "] " + msg;
            values.push_back({e->timestampNs, msg});
        }
        streams.push_back({{"stream", streamLabels}, {"values", values}});
    }
    return json{{"streams", streams}}.dump();
}

auto LokiForwarder::buildMetricsPayload(
    const std::vector<SystemSnapshot>& batch) const -> std::string
{
    json streams = json::array();

    // System level stream — one entry per collection cycle for the whole host
    {
        json streamLabels = {
            {"job",      "obs-agent"},
            {"host",     mCfg.labels.host},
            {"env",      mCfg.labels.env},
            {"platform", mCfg.labels.platform},
            {"app",      "system-metrics"}
        };
        json values = json::array();
        for (const auto& snap : batch) {
            // logfmt lets Grafana parse each field individually with | logfmt
            std::ostringstream msg;
            msg << "uptime_sec="     << snap.uptimeSec
                << " cpu_percent="   << snap.cpuUsagePercent
                << " cpu_cores="     << snap.cpuCoreCount
                << " mem_total_kb="  << snap.memTotalKb
                << " mem_used_kb="   << snap.memUsedKb
                << " mem_avail_kb="  << snap.memAvailableKb
                << " disk_total_kb=" << snap.diskTotalKb
                << " disk_used_kb="  << snap.diskUsedKb
                << " disk_avail_kb=" << snap.diskAvailableKb;
            values.push_back({snap.timestampNs, msg.str()});
        }
        streams.push_back({{"stream", streamLabels}, {"values", values}});
    }

    // Process level streams — one Loki stream per process name so the
    // `process` label is queryable and the Grafana dropdown populates itself
    {
        std::map<std::string, json> byProcess;
        for (const auto& snap : batch) {
            for (const auto& proc : snap.processes) {
                std::ostringstream msg;
                msg << "pid="          << proc.pid
                    << " cpu_percent=" << proc.cpuPercent
                    << " mem_rss_kb="  << proc.memRssKb
                    << " state="       << proc.state;
                byProcess[proc.name].push_back({snap.timestampNs, msg.str()});
            }
        }
        for (auto& [procName, values] : byProcess) {
            json streamLabels = {
                {"job",      "obs-agent"},
                {"host",     mCfg.labels.host},
                {"env",      mCfg.labels.env},
                {"platform", mCfg.labels.platform},
                {"app",      "process-metrics"},
                {"process",  procName}
            };
            streams.push_back({{"stream", streamLabels}, {"values", values}});
        }
    }

    return json{{"streams", streams}}.dump();
}

auto LokiForwarder::sendLogs(const std::vector<LogEntry>& batch) -> bool {
    return httpPost(buildLogPayload(batch));
}

auto LokiForwarder::sendMetrics(const std::vector<SystemSnapshot>& batch) -> bool {
    return httpPost(buildMetricsPayload(batch));
}

auto LokiForwarder::httpPost(const std::string& body) const -> bool {
    try {
        httplib::Client cli(mCfg.loki.host, mCfg.loki.port);
        const int secs = mCfg.loki.timeoutMs / 1000;
        const int us   = (mCfg.loki.timeoutMs % 1000) * 1000;
        cli.set_connection_timeout(secs, us);
        cli.set_read_timeout(secs, us);

        auto res = cli.Post(mCfg.loki.pushPath, body, "application/json");
        if (!res) {
            Logger::error("LokiForwarder")
                << "HTTP error: " << httplib::to_string(res.error());
            return false;
        }
        if (res->status != 200 && res->status != 204) {
            Logger::error("LokiForwarder")
                << "Loki returned HTTP " << res->status
                << " — " << res->body;
            return false;
        }
        return true;
    } catch (const std::exception& ex) {
        Logger::error("LokiForwarder") << "unexpected exception: " << ex.what();
        return false;
    }
}

} // namespace obs
