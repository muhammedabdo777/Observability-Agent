#include "Config.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <stdexcept>

using json = nlohmann::json;

namespace obs {

auto Config::load(const std::string& filePath) -> Config {
    std::ifstream file(filePath);
    if (!file.is_open())
        throw std::runtime_error("Cannot open configuration file: " + filePath);

    json j;
    try {
        file >> j;
    } catch (const json::exception& ex) {
        throw std::runtime_error(
            std::string("Configuration JSON parse error: ") + ex.what());
    }

    Config cfg;

    // Loki connection settings
    if (j.contains("loki")) {
        const auto& lj        = j["loki"];
        cfg.loki.host            = lj.value("host",            cfg.loki.host);
        cfg.loki.port            = lj.value("port",            cfg.loki.port);
        cfg.loki.pushPath        = lj.value("pushPath",        cfg.loki.pushPath);
        cfg.loki.timeoutMs       = lj.value("timeoutMs",       cfg.loki.timeoutMs);
        cfg.loki.batchSize       = lj.value("batchSize",       cfg.loki.batchSize);
        cfg.loki.flushIntervalMs = lj.value("flushIntervalMs", cfg.loki.flushIntervalMs);
    }

    // Log sources to tail
    if (j.contains("sources")) {
        for (const auto& s : j["sources"]) {
            LogSource src;
            src.type     = s.value("type",     std::string{});
            src.path     = s.value("path",     std::string{});
            src.appLabel = s.value("appLabel", std::string{});
            if (src.type.empty())
                throw std::runtime_error("A log source is missing the required 'type' field");
            cfg.sources.push_back(std::move(src));
        }
    }

    // Static stream labels attached to all Loki streams
    if (j.contains("labels")) {
        const auto& lj    = j["labels"];
        cfg.labels.host     = lj.value("host",     std::string{});
        cfg.labels.env      = lj.value("env",      std::string{});
        cfg.labels.platform = lj.value("platform", std::string{});
    }

    // Fill in the platform label automatically when the config leaves it blank
    if (cfg.labels.platform.empty()) {
#if defined(__QNX__)
        cfg.labels.platform = "qnx";
#else
        cfg.labels.platform = "linux";
#endif
    }

    // Metrics collection toggles
    if (j.contains("metrics")) {
        const auto& mj           = j["metrics"];
        cfg.metrics.enabled          = mj.value("enabled",          cfg.metrics.enabled);
        cfg.metrics.intervalMs       = mj.value("intervalMs",       cfg.metrics.intervalMs);
        cfg.metrics.collectCpu       = mj.value("collectCpu",       cfg.metrics.collectCpu);
        cfg.metrics.collectMemory    = mj.value("collectMemory",    cfg.metrics.collectMemory);
        cfg.metrics.collectDisk      = mj.value("collectDisk",      cfg.metrics.collectDisk);
        cfg.metrics.collectProcesses = mj.value("collectProcesses", cfg.metrics.collectProcesses);
    }

    // Optional process allowlist — empty means collect every process
    if (j.contains("processFilter") && j["processFilter"].is_array())
        for (const auto& name : j["processFilter"])
            cfg.processFilter.push_back(name.get<std::string>());

    return cfg;
}

} // namespace obs
