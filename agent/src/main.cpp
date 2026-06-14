#include "AgentCore.hpp"
#include "Config.hpp"
#include "Logger.hpp"

#include <csignal>
#include <cstdlib>

/**
 * @ReqTrace: SWS_OBS_00001
 * @brief Signal bridge — routes OS signals to the running AgentCore instance.
 *
 * C signal handlers cannot safely hold C++ references, so a raw pointer is
 * set once before entering the main loop and cleared on exit.
 */
static obs::AgentCore* gAgent = nullptr;

static auto onSignal(int /*signum*/) -> void {
    if (gAgent) gAgent->stop();
}

/**
 * @ReqTrace: SWS_OBS_00002
 * @brief Application entry point.
 *
 * Accepts an optional path to the JSON configuration file as the first
 * argument. Falls back to "config.json" in the working directory when
 * no argument is supplied.
 */
auto main(int argc, char* argv[]) -> int {
    const std::string configPath = (argc > 1) ? argv[1] : "config.json";

    // Load and validate the configuration before touching any system resources
    obs::Config cfg;
    try {
        cfg = obs::Config::load(configPath);
    } catch (const std::exception& ex) {
        obs::Logger::error("main") << "configuration error: " << ex.what();
        return EXIT_FAILURE;
    }

    std::signal(SIGINT,  onSignal);
    std::signal(SIGTERM, onSignal);

    obs::AgentCore agent(std::move(cfg));
    gAgent = &agent;
    agent.run();
    gAgent = nullptr;

    return EXIT_SUCCESS;
}
