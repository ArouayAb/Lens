#pragma once

// The log of the engine: a few lines at the places where something happens that is worth knowing about afterwards. Not a trace of every call.
//
//     LENS_LOG(info, "Vulkan device chosen: {} ({} MB of memory)", name, megabytes);
//     LENS_LOG(warn, "texture {} is not a power of two", path);
//
// The text is a std::format string (checked when the code is compiled). Levels: trace, debug, info, warn, error. They are chosen at run time with
// the environment variable LENS_LOG (see docs/logging.md); a line whose level nobody wants costs one comparison, and its arguments are not evaluated.
//
// Logging is on in Debug builds and off in every other build type (LENS_LOGGING, see CMakeLists.txt). When it is off the macro still checks the
// format string against its arguments, but nothing is compiled or evaluated, and the program does not contain the logging library.

#include <format>
#include <functional>
#include <string_view>
#include <utility>

#if LENS_LOGGING

namespace Lens::Internal::Log {

    enum class Level : int { trace, debug, info, warn, error, off };

    // Whether a message of this level would be written anywhere. Cheap: the macro asks before it formats anything.
    [[nodiscard]] bool enabled(Level level) noexcept;

    // Writes one line. Never throws: a log that fails must not take the program with it.
    void write(Level level, std::string_view text) noexcept;

    // A tap sees every line of at least the level `lowest`, whatever the environment says about the file and the console (the inspection server turns warnings and errors into events a client can read).
    // There is one tap at most; an empty one ends it. The tap is called on the thread that writes the line (any thread), once for each line, and must not throw or write a log line itself.
    using Tap = std::function<void(Level level, std::string_view text)>;
    void setTap(Tap tap, Level lowest);

    template<typename... Arguments>
    void message(Level level, std::format_string<Arguments...> format, Arguments&&... arguments) noexcept
    {
        try {
            write(level, std::format(format, std::forward<Arguments>(arguments)...));
        } catch (...) {
        }
    }

} // namespace Lens::Internal::Log

#define LENS_LOG(level, ...)                                                                                                      \
    do {                                                                                                                          \
        if (::Lens::Internal::Log::enabled(::Lens::Internal::Log::Level::level)) {                                                \
            ::Lens::Internal::Log::message(::Lens::Internal::Log::Level::level, __VA_ARGS__);                                    \
        }                                                                                                                         \
    } while (false)

#else // logging is off: nothing is compiled or evaluated (sizeof does not evaluate), but the text is still checked against its arguments

#define LENS_LOG(level, ...) static_cast<void>(sizeof(::std::format(__VA_ARGS__)))

#endif
