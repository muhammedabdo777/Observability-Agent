#pragma once

#include <string>
#include <functional>
#include <memory>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00300
 * @brief Carries a single log line captured from any log source.
 *
 * The timestampNs field holds Unix epoch nanoseconds as a decimal string,
 * which is the format expected by the Loki push API.
 */
struct LogEntry {
    std::string timestampNs;    ///< Unix nanoseconds as a decimal string
    std::string message;        ///< Raw log line text
    std::string appLabel;       ///< Loki {app} label value
    std::string processName;    ///< Process name when available, empty otherwise
    int         pid{0};         ///< Process ID, zero when unknown
};

/**
 * @ReqTrace: SWS_OBS_00301
 * @brief Callback invoked by a log reader for each new line it captures.
 */
using LogCallback = std::function<void(LogEntry)>;

/**
 * @ReqTrace: SWS_OBS_00302
 * @brief Abstract interface for all log source readers.
 *
 * Concrete implementations are selected at compile time via the factory:
 *   - FileTailReader  — tails a text file, works on Linux and QNX
 *   - Slog2Reader     — reads the QNX system log ring buffer (QNX only)
 *
 * Each reader runs its work on a dedicated background thread. The callback
 * is invoked from that thread, so it must be thread-safe.
 */
class LogReader {
public:
    virtual ~LogReader() = default;

    /**
     * @ReqTrace: SWS_OBS_00303
     * @brief Spawns the background thread and begins delivering log entries.
     * @param callback Invoked for every new log line. Called from a worker thread.
     */
    virtual auto start(LogCallback callback) -> void = 0;

    /**
     * @ReqTrace: SWS_OBS_00304
     * @brief Signals the worker thread to stop and blocks until it has exited.
     */
    virtual auto stop() -> void = 0;

    /**
     * @ReqTrace: SWS_OBS_00305
     * @brief Factory that returns the correct reader for the given source type and platform.
     * @param type     "file", "syslog", or "slog2"
     * @param path     Filesystem path for file-based sources
     * @param appLabel Value to attach to the {app} Loki label
     */
    static auto create(
        const std::string& type,
        const std::string& path,
        const std::string& appLabel) -> std::unique_ptr<LogReader>;
};

} // namespace obs
