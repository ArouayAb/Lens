// The log: spdlog behind the two functions of Log.hpp. Only compiled in when logging is on (LENS_LOGGING).
#include "util/diagnostics/Log.hpp"

#if LENS_LOGGING

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <mutex>

namespace Lens::Internal::Log {

    namespace {

        // The settings of the log come from the environment, so no code has to change to look at a different level:
        //   LENS_LOG          the level of the file: trace, debug (the default), info, warn, error or off
        //   LENS_LOG_FILE     where the file is; "off" for no file. By default a file called lens.log in the log folder of the user
        //   LENS_LOG_CONSOLE  the level of the console (standard error); warn by default, so the console stays quiet
        // Nothing of this is looked at before the first log line, and the log is never destroyed: functions that log while the program shuts down
        // must still find it.
        struct Sinks {
            std::shared_ptr<spdlog::logger> logger;
            std::atomic<int> lowest{static_cast<int>(Level::off)}; // the lowest level any sink wants: below it nothing is formatted
            std::atomic<int> tapLowest{static_cast<int>(Level::off)}; // the lowest level the tap wants (off: there is none)
            std::mutex tapMutex;                                      // guards `tap`
            std::shared_ptr<const Tap> tap;
        };

        spdlog::level::level_enum toSpdlog(Level level)
        {
            switch (level) {
                case Level::trace: return spdlog::level::trace;
                case Level::debug: return spdlog::level::debug;
                case Level::info: return spdlog::level::info;
                case Level::warn: return spdlog::level::warn;
                case Level::error: return spdlog::level::err;
                case Level::off: break;
            }
            return spdlog::level::off;
        }

        Level parseLevel(const char* text, Level fallback)
        {
            if (text == nullptr) return fallback;
            std::string lower(text);
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower == "trace") return Level::trace;
            if (lower == "debug") return Level::debug;
            if (lower == "info") return Level::info;
            if (lower == "warn" || lower == "warning") return Level::warn;
            if (lower == "error") return Level::error;
            if (lower == "off") return Level::off;
            return fallback;
        }

        std::filesystem::path logFolder()
        {
            const auto fromEnvironment = [](const char* name) {
                const char* value = std::getenv(name);
                return value != nullptr ? std::filesystem::path(value) : std::filesystem::path();
            };
#if defined(_WIN32)
            return fromEnvironment("LOCALAPPDATA") / "Lens" / "logs";
#elif defined(__APPLE__)
            return fromEnvironment("HOME") / "Library" / "Logs" / "Lens";
#else
            const std::filesystem::path state = fromEnvironment("XDG_STATE_HOME");
            return (!state.empty() ? state : fromEnvironment("HOME") / ".local" / "state") / "lens";
#endif
        }

        Sinks& sinks()
        {
            static Sinks* instance = [] {
                auto* made = new Sinks; // never destroyed, on purpose
                try {
                    const Level fileLevel = parseLevel(std::getenv("LENS_LOG"), Level::debug);
                    const Level consoleLevel = parseLevel(std::getenv("LENS_LOG_CONSOLE"), Level::warn);

                    std::vector<spdlog::sink_ptr> list;
                    int lowest = static_cast<int>(Level::off);

                    const char* fileSetting = std::getenv("LENS_LOG_FILE");
                    const bool wantFile = fileLevel != Level::off && !(fileSetting != nullptr && std::string(fileSetting) == "off");
                    if (wantFile) {
                        std::filesystem::path path = fileSetting != nullptr && *fileSetting != '\0' ? std::filesystem::path(fileSetting) : logFolder() / "lens.log";
                        std::error_code error;
                        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), error);
                        auto file = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(path.string(), 8 * 1024 * 1024, 3);
                        file->set_level(toSpdlog(fileLevel));
                        list.push_back(file);
                        lowest = std::min(lowest, static_cast<int>(fileLevel));
                    }
                    if (consoleLevel != Level::off) {
                        auto console = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
                        console->set_level(toSpdlog(consoleLevel));
                        list.push_back(console);
                        lowest = std::min(lowest, static_cast<int>(consoleLevel));
                    }
                    made->logger = std::make_shared<spdlog::logger>("lens", list.begin(), list.end());
                    made->logger->set_level(spdlog::level::trace);
                    made->logger->set_pattern("%Y-%m-%d %H:%M:%S.%e [%l] [t%t] %v");
                    made->logger->flush_on(spdlog::level::warn);
                    made->lowest = lowest;
                } catch (const std::exception&) {
                    made->lowest = static_cast<int>(Level::off); // a log that cannot be opened is no log
                }
                return made;
            }();
            return *instance;
        }

    } // namespace

    bool enabled(Level level) noexcept
    {
        const Sinks& log = sinks();
        return static_cast<int>(level) >= std::min(log.lowest.load(std::memory_order_relaxed), log.tapLowest.load(std::memory_order_relaxed));
    }

    void setTap(Tap tap, Level lowest)
    {
        Sinks& log = sinks();
        const std::lock_guard<std::mutex> lock(log.tapMutex);
        if (tap) {
            log.tap = std::make_shared<const Tap>(std::move(tap));
            log.tapLowest.store(static_cast<int>(lowest), std::memory_order_relaxed);
        } else {
            log.tapLowest.store(static_cast<int>(Level::off), std::memory_order_relaxed);
            log.tap.reset();
        }
    }

    void write(Level level, std::string_view text) noexcept
    {
        try {
            Sinks& log = sinks();
            if (log.logger) log.logger->log(toSpdlog(level), "{}", text);
            if (static_cast<int>(level) >= log.tapLowest.load(std::memory_order_relaxed)) {
                std::shared_ptr<const Tap> tap;
                {
                    const std::lock_guard<std::mutex> lock(log.tapMutex);
                    tap = log.tap;
                }
                if (tap) (*tap)(level, text); // outside the lock, so that a tap may end itself
            }
        } catch (...) {
        }
    }

} // namespace Lens::Internal::Log

#endif
