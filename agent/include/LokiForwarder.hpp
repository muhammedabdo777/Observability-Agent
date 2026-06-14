#pragma once

#include "Config.hpp"
#include "LogReader.hpp"
#include "MetricsCollector.hpp"

#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <condition_variable>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00500
 * @brief Buffers log entries and system snapshots, then forwards them to Loki
 *        in batches over HTTP.
 *
 * Both pushLog() and pushMetrics() are thread-safe and may be called
 * concurrently from multiple reader threads. A single background flush thread
 * drains the buffers and posts JSON payloads to the Loki push API at the
 * interval configured by LokiConfig::flushIntervalMs.
 *
 * On send failure the batch is retained and retried on the next cycle.
 * A final flush is performed during stop() to avoid losing buffered data
 * on graceful shutdown.
 */
class LokiForwarder {
public:

    /**
     * @ReqTrace: SWS_OBS_00501
     * @brief Constructs the forwarder with the given agent configuration.
     */
    explicit LokiForwarder(const Config& cfg);

    ~LokiForwarder();

    /**
     * @ReqTrace: SWS_OBS_00502
     * @brief Enqueues a log entry for the next flush cycle.
     *        Safe to call from any thread.
     */
    auto pushLog(LogEntry entry) -> void;

    /**
     * @ReqTrace: SWS_OBS_00503
     * @brief Enqueues a system metrics snapshot for the next flush cycle.
     *        Safe to call from any thread.
     */
    auto pushMetrics(SystemSnapshot snapshot) -> void;

    /**
     * @ReqTrace: SWS_OBS_00504
     * @brief Starts the background flush thread.
     */
    auto start() -> void;

    /**
     * @ReqTrace: SWS_OBS_00505
     * @brief Stops the flush thread after performing a final drain of the buffer.
     */
    auto stop() -> void;

private:

    auto flushLoop()                                            -> void;
    auto sendLogs   (const std::vector<LogEntry>&       batch) -> bool;
    auto sendMetrics(const std::vector<SystemSnapshot>& batch) -> bool;
    auto buildLogPayload    (const std::vector<LogEntry>&       batch) const -> std::string;
    auto buildMetricsPayload(const std::vector<SystemSnapshot>& batch) const -> std::string;
    auto httpPost(const std::string& body)                             const -> bool;

    Config                       mCfg;
    std::deque<LogEntry>         mLogBuffer;
    std::deque<SystemSnapshot>   mMetricsBuffer;
    std::mutex                   mBufferMutex;
    std::condition_variable      mFlushCv;
    std::thread                  mFlushThread;
    std::atomic<bool>            mRunning{false};
};

} // namespace obs
