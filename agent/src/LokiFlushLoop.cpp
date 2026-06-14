#include "LokiForwarder.hpp"
#include "Logger.hpp"

#include <chrono>
#include <thread>
#include <vector>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00510
 * @brief Background thread that drains the log and metrics buffers and
 *        forwards batches to Loki on a configurable interval.
 *
 * The loop wakes either when the condition variable is notified by a push
 * call or when the flush interval elapses, whichever comes first.
 * On shutdown a final drain ensures no buffered data is discarded.
 */
auto LokiForwarder::flushLoop() -> void {
    const auto interval = std::chrono::milliseconds(mCfg.loki.flushIntervalMs);

    while (mRunning) {
        std::unique_lock<std::mutex> lock(mBufferMutex);
        mFlushCv.wait_for(lock, interval, [this] {
            return !mLogBuffer.empty() || !mMetricsBuffer.empty() || !mRunning;
        });

        // Pull up to batchSize entries from each buffer while holding the lock
        std::vector<LogEntry> logs;
        while (!mLogBuffer.empty() &&
               static_cast<int>(logs.size()) < mCfg.loki.batchSize) {
            logs.push_back(std::move(mLogBuffer.front()));
            mLogBuffer.pop_front();
        }

        std::vector<SystemSnapshot> metrics;
        while (!mMetricsBuffer.empty() &&
               static_cast<int>(metrics.size()) < mCfg.loki.batchSize) {
            metrics.push_back(std::move(mMetricsBuffer.front()));
            mMetricsBuffer.pop_front();
        }
        lock.unlock();

        if (!logs.empty()    && !sendLogs(logs))
            Logger::warn("LokiForwarder") << "log batch send failed — will retry";
        if (!metrics.empty() && !sendMetrics(metrics))
            Logger::warn("LokiForwarder") << "metrics batch send failed — will retry";
    }

    // Final drain so no data is lost on graceful shutdown
    std::vector<LogEntry>       remainingLogs;
    std::vector<SystemSnapshot> remainingMetrics;
    {
        std::lock_guard<std::mutex> lock(mBufferMutex);
        remainingLogs    = {mLogBuffer.begin(),     mLogBuffer.end()};
        remainingMetrics = {mMetricsBuffer.begin(), mMetricsBuffer.end()};
    }
    if (!remainingLogs.empty())    sendLogs(remainingLogs);
    if (!remainingMetrics.empty()) sendMetrics(remainingMetrics);
}

} // namespace obs
