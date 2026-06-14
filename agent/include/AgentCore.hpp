#pragma once

#include "Config.hpp"
#include "LogReader.hpp"
#include "LokiForwarder.hpp"
#include "MetricsCollector.hpp"

#include <vector>
#include <memory>
#include <atomic>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00600
 * @brief Top-level orchestrator that owns and coordinates all agent components.
 *
 * AgentCore is the single point of control for the agent's lifecycle.
 * It creates the forwarder, starts all log readers and the metrics collector,
 * then blocks in run() until stop() is called — typically from a signal handler.
 *
 * Shutdown is graceful: all readers are stopped first to prevent new data
 * from arriving, then the forwarder performs a final flush before exiting.
 */
class AgentCore {
public:

    /**
     * @ReqTrace: SWS_OBS_00601
     * @brief Takes ownership of the configuration and prepares the agent for startup.
     */
    explicit AgentCore(Config cfg);

    ~AgentCore();

    /**
     * @ReqTrace: SWS_OBS_00602
     * @brief Starts all components and blocks until stop() is called.
     *
     * This is the main entry point after construction. It initialises the
     * forwarder, log readers, and metrics collector in order, then enters
     * a sleep loop. Returns only after stop() has been called and all
     * components have shut down cleanly.
     */
    auto run() -> void;

    /**
     * @ReqTrace: SWS_OBS_00603
     * @brief Signals the run loop to exit. Safe to call from a signal handler.
     *
     * Does not block — the actual teardown happens inside run() on the
     * thread that called it.
     */
    auto stop() -> void;

private:

    /**
     * @brief Starts one log reader per configured source and wires it to the forwarder.
     */
    auto startLogReaders() -> void;

    /**
     * @brief Starts the metrics collector and wires its output to the forwarder.
     */
    auto startMetricsCollector() -> void;

    /**
     * @brief Returns true when a process name should be collected.
     *        Always true when the process filter list is empty.
     */
    auto processAllowed(const std::string& processName) const -> bool;

    Config                                   mCfg;
    std::unique_ptr<LokiForwarder>           mForwarder;
    std::vector<std::unique_ptr<LogReader>>  mReaders;
    std::unique_ptr<MetricsCollector>        mMetricsCollector;
    std::atomic<bool>                        mRunning{false};
};

} // namespace obs
