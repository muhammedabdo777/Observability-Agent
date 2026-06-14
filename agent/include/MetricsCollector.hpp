#pragma once

#include "Config.hpp"
#include <string>
#include <vector>
#include <functional>
#include <memory>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00400
 * @brief A snapshot of one process at a single point in time.
 */
struct ProcessInfo {
    int         pid;
    std::string name;
    float       cpuPercent;     ///< Percentage of one CPU core consumed
    long        memRssKb;       ///< Resident set size in kilobytes
    std::string state;          ///< "running" | "sleeping" | "zombie" | "stopped"
};

/**
 * @ReqTrace: SWS_OBS_00401
 * @brief A complete system metrics snapshot collected at one instant.
 *
 * All memory and disk figures are in kilobytes so they fit comfortably
 * in a long and remain human-readable in logfmt output without unit conversion.
 */
struct SystemSnapshot {
    std::string timestampNs;            ///< Unix nanoseconds as a decimal string

    long  uptimeSec{0};                 ///< Seconds since last boot (/proc/uptime)

    float cpuUsagePercent{0.0f};        ///< System-wide CPU usage as a percentage [0,100]
    int   cpuCoreCount{0};              ///< Number of logical CPU cores

    long  memTotalKb{0};                ///< Total installed physical memory
    long  memAvailableKb{0};            ///< Memory available to new processes
    long  memUsedKb{0};                 ///< Memory actively in use

    long  diskTotalKb{0};               ///< Total size of the root filesystem
    long  diskUsedKb{0};                ///< Space consumed on the root filesystem
    long  diskAvailableKb{0};           ///< Free space on the root filesystem

    std::vector<ProcessInfo> processes; ///< All running processes (or filtered subset)
};

/**
 * @ReqTrace: SWS_OBS_00402
 * @brief Callback invoked by the collector each time a new snapshot is ready.
 */
using MetricsCallback = std::function<void(SystemSnapshot)>;

/**
 * @ReqTrace: SWS_OBS_00403
 * @brief Abstract interface for platform-specific metrics collection.
 *
 * Concrete implementations:
 *   - LinuxMetricsCollector  — reads /proc on Linux
 *   - QnxMetricsCollector    — uses QNX devctl and /proc (QNX only)
 *
 * The collector runs on a dedicated background thread and invokes the
 * callback at the interval defined by MetricsConfig::intervalMs.
 */
class MetricsCollector {
public:
    virtual ~MetricsCollector() = default;

    /**
     * @ReqTrace: SWS_OBS_00404
     * @brief Starts the background collection thread.
     * @param callback Invoked with a fresh snapshot on every collection cycle.
     */
    virtual auto start(MetricsCallback callback) -> void = 0;

    /**
     * @ReqTrace: SWS_OBS_00405
     * @brief Stops the background thread and waits for it to finish.
     */
    virtual auto stop() -> void = 0;

    /**
     * @ReqTrace: SWS_OBS_00406
     * @brief Factory that returns the correct implementation for the current platform.
     */
    static auto create(const Config& cfg) -> std::unique_ptr<MetricsCollector>;
};

} // namespace obs
