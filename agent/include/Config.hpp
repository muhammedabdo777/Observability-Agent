#pragma once

#include <string>
#include <vector>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00101
 * @brief Holds connection and batching settings for the Loki push endpoint.
 *
 * All timeout and interval values are in milliseconds.
 */
struct LokiConfig {
    std::string host            = "localhost";
    int         port            = 3100;
    std::string pushPath        = "/loki/api/v1/push";
    int         timeoutMs       = 5000;
    int         batchSize       = 30;
    int         flushIntervalMs = 2000;
};

/**
 * @ReqTrace: SWS_OBS_00102
 * @brief Describes a single log source the agent should tail.
 *
 * The type field selects the reader implementation:
 * "file" and "syslog" both tail a filesystem path,
 * "slog2" reads the QNX system log ring buffer.
 */
struct LogSource {
    std::string type;       ///< "file" | "syslog" | "slog2"
    std::string path;       ///< Absolute path to the log file
    std::string appLabel;   ///< Value attached to the {app} Loki label
};

/**
 * @ReqTrace: SWS_OBS_00103
 * @brief Static labels attached to every log stream forwarded to Loki.
 *
 * The platform field is filled in automatically at startup when left empty.
 */
struct StreamLabels {
    std::string host;
    std::string env;
    std::string platform;   ///< "linux" | "qnx" — auto-detected when empty
};

/**
 * @ReqTrace: SWS_OBS_00104
 * @brief Controls which system metrics are collected and how often.
 */
struct MetricsConfig {
    bool enabled          = true;
    int  intervalMs       = 5000;
    bool collectCpu       = true;
    bool collectMemory    = true;
    bool collectDisk      = true;
    bool collectProcesses = true;
};

/**
 * @ReqTrace: SWS_OBS_00100
 * @brief Root configuration loaded from the JSON file on disk.
 *
 * The processFilter list is optional. When left empty the agent collects
 * all running processes, which gives full visibility at the cost of higher
 * Loki ingestion volume on targets with many processes. When populated,
 * only the named processes are forwarded — useful on busy general-purpose
 * Linux systems where noise is a concern. Either way, Grafana's Process
 * dropdown lets the operator filter the view at query time.
 */
struct Config {
    LokiConfig              loki;
    std::vector<LogSource>  sources;
    StreamLabels            labels;
    MetricsConfig           metrics;
    std::vector<std::string> processFilter;   ///< Empty means collect everything

    /**
     * @ReqTrace: SWS_OBS_00105
     * @brief Loads and validates a JSON configuration file from disk.
     * @param filePath Absolute or relative path to the JSON file.
     * @return Fully populated Config instance.
     * @throws std::runtime_error when the file cannot be opened or parsed.
     */
    static auto load(const std::string& filePath) -> Config;
};

} // namespace obs
