#pragma once

#include <string>
#include <iostream>
#include <sstream>
#include <chrono>
#include <iomanip>
#include <mutex>

namespace obs {

/**
 * @ReqTrace: SWS_OBS_00200
 * @brief Severity levels for structured console output.
 */
enum class LogLevel { Debug, Info, Warn, Error };

/**
 * @ReqTrace: SWS_OBS_00201
 * @brief Minimal thread-safe structured logger that writes to stdout and stderr.
 *
 * Each call to debug(), info(), warn(), or error() returns a temporary Entry
 * object. The message is assembled via operator<< and flushed to the console
 * when the Entry goes out of scope at the end of the statement.
 *
 * Example:
 * @code
 *   Logger::info("AgentCore") << "started on platform " << platformName;
 * @endcode
 */
class Logger {
public:

    /**
     * @ReqTrace: SWS_OBS_00202
     * @brief RAII log-line builder — writes the assembled message on destruction.
     */
    class Entry {
    public:
        Entry(LogLevel level, std::string component)
            : mLevel(level), mComponent(std::move(component)) {}

        ~Entry() {
            static std::mutex mx;
            std::lock_guard<std::mutex> lock(mx);
            auto& out = (mLevel >= LogLevel::Warn) ? std::cerr : std::cout;
            out << timestamp() << " " << levelTag()
                << " [" << mComponent << "] " << mStream.str() << "\n";
        }

        template <typename T>
        auto operator<<(const T& value) -> Entry& {
            mStream << value;
            return *this;
        }

    private:
        /**
         * @brief Formats the current UTC time as ISO-8601 with milliseconds.
         */
        static auto timestamp() -> std::string {
            using namespace std::chrono;
            auto now  = system_clock::now();
            auto time = system_clock::to_time_t(now);
            auto ms   = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
            std::ostringstream oss;
            oss << std::put_time(std::gmtime(&time), "%Y-%m-%dT%H:%M:%S")
                << "." << std::setfill('0') << std::setw(3) << ms.count() << "Z";
            return oss.str();
        }

        auto levelTag() const -> std::string_view {
            switch (mLevel) {
                case LogLevel::Debug: return "DBG";
                case LogLevel::Info:  return "INF";
                case LogLevel::Warn:  return "WRN";
                case LogLevel::Error: return "ERR";
            }
            return "   ";
        }

        LogLevel           mLevel;
        std::string        mComponent;
        std::ostringstream mStream;
    };

    /// @brief Creates a debug-severity log entry for the given component.
    static auto debug(const std::string& component) -> Entry { return {LogLevel::Debug, component}; }

    /// @brief Creates an info-severity log entry for the given component.
    static auto info (const std::string& component) -> Entry { return {LogLevel::Info,  component}; }

    /// @brief Creates a warning-severity log entry for the given component.
    static auto warn (const std::string& component) -> Entry { return {LogLevel::Warn,  component}; }

    /// @brief Creates an error-severity log entry for the given component.
    static auto error(const std::string& component) -> Entry { return {LogLevel::Error, component}; }
};

} // namespace obs
