#include "AgentCore.hpp"
#include "Logger.hpp"

#include <chrono>
#include <thread>

namespace obs {

AgentCore::AgentCore(Config cfg) : mCfg(std::move(cfg)) {}

AgentCore::~AgentCore() { stop(); }

auto AgentCore::run() -> void {
    Logger::info("AgentCore")
        << "initialising — host="     << mCfg.labels.host
        << " platform=" << mCfg.labels.platform
        << " env="      << mCfg.labels.env;

    mForwarder = std::make_unique<LokiForwarder>(mCfg);
    mForwarder->start();

    startLogReaders();

    if (mCfg.metrics.enabled)
        startMetricsCollector();

    mRunning = true;
    Logger::info("AgentCore") << "running — send SIGINT or SIGTERM to stop";

    while (mRunning)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Tear down in reverse order: stop new data arriving before flushing
    Logger::info("AgentCore") << "shutting down...";
    if (mMetricsCollector) mMetricsCollector->stop();
    for (auto& reader : mReaders) reader->stop();
    mForwarder->stop();
    Logger::info("AgentCore") << "shutdown complete";
}

auto AgentCore::stop() -> void {
    mRunning = false;
}

auto AgentCore::startLogReaders() -> void {
    if (mCfg.sources.empty()) {
        Logger::warn("AgentCore") << "no log sources configured";
        return;
    }
    for (const auto& src : mCfg.sources) {
        auto reader = LogReader::create(src.type, src.path, src.appLabel);
        reader->start([this](LogEntry entry) {
            // Drop log lines from processes not in the allowlist
            if (!entry.processName.empty() && !processAllowed(entry.processName))
                return;
            mForwarder->pushLog(std::move(entry));
        });
        mReaders.push_back(std::move(reader));
    }
    Logger::info("AgentCore") << mReaders.size() << " log reader(s) started";
}

auto AgentCore::startMetricsCollector() -> void {
    mMetricsCollector = MetricsCollector::create(mCfg);
    mMetricsCollector->start([this](SystemSnapshot snap) {
        mForwarder->pushMetrics(std::move(snap));
    });
    Logger::info("AgentCore") << "metrics collector started";
}

auto AgentCore::processAllowed(const std::string& processName) const -> bool {
    // An empty filter list means every process is welcome
    if (mCfg.processFilter.empty()) return true;
    for (const auto& name : mCfg.processFilter)
        if (name == processName) return true;
    return false;
}

} // namespace obs
