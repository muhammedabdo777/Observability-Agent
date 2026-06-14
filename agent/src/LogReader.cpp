#include "LogReader.hpp"
#include "Logger.hpp"

#include <fstream>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>

#if defined(__QNX__)
#  include <sys/slog2.h>
#endif

namespace obs {

namespace {

/**
 * @ReqTrace: SWS_OBS_00310
 * @brief Tails a text file line by line and delivers new lines to the callback.
 *
 * On startup the file is seeked to the end so only freshly appended lines
 * are forwarded. The reader wakes every 250 ms to check for new content,
 * which keeps CPU usage negligible on embedded targets.
 *
 * Works on both Linux and QNX for any readable text file including syslog.
 */
class FileTailReader final : public LogReader {
public:
    FileTailReader(std::string path, std::string appLabel)
        : mPath(std::move(path)), mAppLabel(std::move(appLabel)) {}

    auto start(LogCallback callback) -> void override {
        mRunning = true;
        mThread  = std::thread([this, callback]() {
            std::ifstream file(mPath);
            if (!file.is_open()) {
                Logger::error("FileTailReader") << "cannot open: " << mPath;
                return;
            }
            file.seekg(0, std::ios::end);

            std::string line;
            while (mRunning) {
                while (std::getline(file, line)) {
                    if (!line.empty())
                        callback(makeEntry(line));
                }
                file.clear();
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        });
        Logger::info("FileTailReader") << "tailing " << mPath;
    }

    auto stop() -> void override {
        mRunning = false;
        if (mThread.joinable()) mThread.join();
        Logger::info("FileTailReader") << "stopped: " << mPath;
    }

private:
    /**
     * @brief Wraps a raw log line in a LogEntry with the current timestamp.
     */
    auto makeEntry(const std::string& message) const -> LogEntry {
        LogEntry e;
        e.timestampNs = nowNs();
        e.message     = message;
        e.appLabel    = mAppLabel;
        return e;
    }

    static auto nowNs() -> std::string {
        using namespace std::chrono;
        auto ns = duration_cast<nanoseconds>(
            system_clock::now().time_since_epoch()).count();
        return std::to_string(ns);
    }

    std::string       mPath;
    std::string       mAppLabel;
    std::atomic<bool> mRunning{false};
    std::thread       mThread;
};


#if defined(__QNX__)
/**
 * @ReqTrace: SWS_OBS_00311
 * @brief Reads new records from the QNX slog2 system log ring buffer.
 *
 * slog2 is the native logging facility on QNX Neutrino. This reader polls
 * the ring buffer every 250 ms using slog2_parse_all() and delivers each
 * record to the callback as a LogEntry. Timestamps come directly from the
 * slog2 record header for accuracy.
 */
class Slog2Reader final : public LogReader {
public:
    explicit Slog2Reader(std::string appLabel)
        : mAppLabel(std::move(appLabel)) {}

    auto start(LogCallback callback) -> void override {
        mRunning = true;
        mThread  = std::thread([this, callback]() {
            struct Context {
                LogCallback*  cb;
                std::string*  appLabel;
            } ctx{&callback, &mAppLabel};

            while (mRunning) {
                slog2_parse_all(nullptr, nullptr,
                    [](slog2_record_t* record, void* userData) -> int {
                        auto* ctx = static_cast<Context*>(userData);
                        LogEntry entry;
                        entry.timestampNs  = std::to_string(
                            static_cast<uint64_t>(record->timestamp) * 1'000'000ULL);
                        entry.message      = record->message ? record->message : "";
                        entry.appLabel     = *ctx->appLabel;
                        entry.processName  = record->app_name ? record->app_name : "";
                        (*ctx->cb)(std::move(entry));
                        return 0;
                    }, &ctx);

                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        });
        Logger::info("Slog2Reader") << "reading QNX slog2 stream";
    }

    auto stop() -> void override {
        mRunning = false;
        if (mThread.joinable()) mThread.join();
    }

private:
    std::string       mAppLabel;
    std::atomic<bool> mRunning{false};
    std::thread       mThread;
};
#endif // __QNX__

} // anonymous namespace


auto LogReader::create(
    const std::string& type,
    const std::string& path,
    const std::string& appLabel) -> std::unique_ptr<LogReader>
{
#if defined(__QNX__)
    if (type == "slog2")
        return std::make_unique<Slog2Reader>(appLabel);
#endif
    return std::make_unique<FileTailReader>(path, appLabel);
}

} // namespace obs
