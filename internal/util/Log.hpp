#pragma once

// Logging of every function: its start with the arguments and its end with the result.
//
//     void Foo::bar(int count, const std::string& name)
//     {
//         LENS_LOG_BEGIN(debug, "Foo::bar", count, name);
//         ...
//         LENS_LOG_END(debug, "Foo::bar");                  // the last thing before the end of the function
//     }
//
//     int Foo::size() const
//     {
//         LENS_LOG_BEGIN(trace, "Foo::size");
//         LENS_RETURN(trace, "Foo::size", items_.size());   // works the result out, logs it, and returns it: nothing runs after the log
//     }
//
// Levels: trace (per frame and per draw: very many lines), debug (everything else) and info (things that are created and destroyed once: the
// engine, the device, the window). They are chosen at run time with the environment variable LENS_LOG (trace, debug, info, warn, error, off).
//
// Logging is on in Debug builds and off in every other build type (LENS_LOGGING, see CMakeLists.txt). When it is off these macros expand to
// nothing, their arguments are never evaluated, and LENS_RETURN is a plain `return`: the program is the one that was written, without logging.
// Where the log goes: see Log.cpp and docs/logging.md.

#if LENS_LOGGING

#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <vector>

namespace Lens::Internal::Log {

    enum class Level : int { trace, debug, info, warn, error, off };

    // Whether a message of this level would be written anywhere. Cheap: the macros ask before they format anything.
    [[nodiscard]] bool enabled(Level level) noexcept;

    // The readable name of a type ("Lens::Rhi::DeviceDesc", not "N4Lens3Rhi10DeviceDescE").
    [[nodiscard]] std::string typeName(const std::type_info& type);

    // Writes one line. Never throws: a log that fails must not take the program with it.
    void write(Level level, std::string_view text) noexcept;

    // --- Describing values -------------------------------------------------------------------------------------------------
    // Arguments and results are of every type there is; what can be shown is shown (numbers, texts, pointers, the math types), the rest is
    // named by its size or by its type. Nothing here copies the value.

    template<typename T>
    std::string describe(const T& value);

    namespace detail {

        template<typename T>
        concept HasXyz = requires(const T& v) { v.x; v.y; v.z; };
        template<typename T>
        concept HasXy = requires(const T& v) { v.x; v.y; };
        template<typename T>
        concept HasWidthHeight = requires(const T& v) { v.width; v.height; };
        template<typename T>
        concept HasRgba = requires(const T& v) { v.r; v.g; v.b; v.a; };
        template<typename T>
        concept HasIndex = requires(const T& v) { v.index; } && !std::is_pointer_v<T>;
        template<typename T>
        concept HasId = requires(const T& v) { v.id; } && !std::is_pointer_v<T>;
        template<typename T>
        concept Sized = requires(const T& v) { v.size(); };

        template<typename T>
        struct IsUniquePtr : std::false_type {};
        template<typename T, typename D>
        struct IsUniquePtr<std::unique_ptr<T, D>> : std::true_type {};
        template<typename T>
        struct IsCharArray : std::false_type {};
        template<size_t N>
        struct IsCharArray<char[N]> : std::true_type {};

        inline std::string quote(std::string_view text)
        {
            constexpr size_t longest = 80;
            std::string result = "\"";
            result += text.substr(0, longest);
            if (text.size() > longest) result += "...";
            result += "\"";
            return result;
        }

    } // namespace detail

    template<typename T>
    std::string describe(const T& value)
    {
        using Plain = std::remove_cvref_t<T>;
        if constexpr (std::is_same_v<Plain, bool>) {
            return value ? "true" : "false";
        } else if constexpr (std::is_same_v<Plain, char> || std::is_same_v<Plain, signed char> || std::is_same_v<Plain, unsigned char>) {
            return std::to_string(static_cast<int>(value));
        } else if constexpr (std::is_arithmetic_v<Plain>) {
            return std::format("{}", value);
        } else if constexpr (std::is_enum_v<Plain>) {
            return std::format("{}", static_cast<std::underlying_type_t<Plain>>(value));
        } else if constexpr (std::is_same_v<Plain, std::string> || std::is_same_v<Plain, std::string_view>) {
            return detail::quote(value);
        } else if constexpr (std::is_same_v<Plain, const char*> || std::is_same_v<Plain, char*>) {
            return value == nullptr ? std::string("null") : detail::quote(value);
        } else if constexpr (std::is_same_v<Plain, std::nullptr_t>) {
            return "null";
        } else if constexpr (std::is_function_v<std::remove_pointer_t<Plain>> && std::is_pointer_v<Plain>) {
            return "<function>"; // function pointers have no address that can be shown as an object pointer
        } else if constexpr (std::is_pointer_v<Plain>) {
            return value == nullptr ? std::string("null") : std::format("{}", static_cast<const void*>(value));
        } else if constexpr (detail::IsCharArray<Plain>::value) {
            return detail::quote(value); // a text written in the code
        } else if constexpr (detail::IsUniquePtr<Plain>::value) {
            return value ? std::format("{}", static_cast<const void*>(value.get())) : std::string("null");
        } else if constexpr (detail::HasRgba<Plain>) {
            return std::format("rgba({}, {}, {}, {})", static_cast<double>(value.r), static_cast<double>(value.g), static_cast<double>(value.b), static_cast<double>(value.a));
        } else if constexpr (detail::HasXyz<Plain> && requires { value.w; }) {
            return std::format("({}, {}, {}, {})", static_cast<double>(value.x), static_cast<double>(value.y), static_cast<double>(value.z), static_cast<double>(value.w));
        } else if constexpr (detail::HasXyz<Plain>) {
            return std::format("({}, {}, {})", static_cast<double>(value.x), static_cast<double>(value.y), static_cast<double>(value.z));
        } else if constexpr (detail::HasXy<Plain>) {
            return std::format("({}, {})", static_cast<double>(value.x), static_cast<double>(value.y));
        } else if constexpr (detail::HasWidthHeight<Plain>) {
            return std::format("{}x{}", static_cast<long long>(value.width), static_cast<long long>(value.height));
        } else if constexpr (detail::HasIndex<Plain>) {
            return std::format("#{}", static_cast<long long>(value.index));
        } else if constexpr (detail::HasId<Plain>) {
            return std::format("#{}", static_cast<long long>(value.id));
        } else if constexpr (detail::Sized<Plain>) {
            return std::format("[{} items]", static_cast<size_t>(value.size()));
        } else if constexpr (std::is_same_v<Plain, std::source_location>) {
            return "location";
        } else {
            return "<" + typeName(typeid(Plain)) + ">";
        }
    }

    // "count=3, name=\"mesh\"" from the argument names the macro wrote down (a text like "count, name") and the values.
    template<typename... Values>
    std::string arguments(std::string_view names, const Values&... values)
    {
        std::string result;
        size_t position = 0;
        const auto next = [&]() -> std::string_view {
            const size_t comma = names.find(',', position);
            std::string_view name = names.substr(position, comma == std::string_view::npos ? comma : comma - position);
            position = comma == std::string_view::npos ? names.size() : comma + 1;
            while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
            return name;
        };
        const auto add = [&](const auto& value) {
            if (!result.empty()) result += ", ";
            result += next();
            result += '=';
            result += describe(value);
        };
        (add(values), ...);
        return result;
    }

    // The start and the end lines. `text` makes the arguments (or the result), and is only called when the line is going to be written.
    void begin(Level level, std::string_view function, const std::function<std::string()>& arguments) noexcept;
    void end(Level level, std::string_view function, const std::function<std::string()>& result) noexcept;
    void end(Level level, std::string_view function) noexcept;

    // An error that was caught and turned into a return value (see util/Errors.hpp).
    void caught(std::string_view function, std::string_view message) noexcept;

} // namespace Lens::Internal::Log

#define LENS_LOG_LEVEL_(level) ::Lens::Internal::Log::Level::level

#define LENS_LOG_BEGIN(level, name, ...)                                                                                          \
    do {                                                                                                                          \
        if (::Lens::Internal::Log::enabled(LENS_LOG_LEVEL_(level))) {                                                             \
            ::Lens::Internal::Log::begin(LENS_LOG_LEVEL_(level), name,                                                            \
                                         [&]() -> std::string { return ::Lens::Internal::Log::arguments(#__VA_ARGS__ __VA_OPT__(, ) __VA_ARGS__); }); \
        }                                                                                                                         \
    } while (false)

// The end of a function without a result (or, with one argument, an end that names its result).
#define LENS_LOG_END(level, name, ...)                                                                                            \
    do {                                                                                                                          \
        if (::Lens::Internal::Log::enabled(LENS_LOG_LEVEL_(level))) {                                                             \
            __VA_OPT__(::Lens::Internal::Log::end(LENS_LOG_LEVEL_(level), name, [&]() -> std::string { return ::Lens::Internal::Log::describe(__VA_ARGS__); });) \
            if constexpr (sizeof(#__VA_ARGS__) == 1) ::Lens::Internal::Log::end(LENS_LOG_LEVEL_(level), name);                    \
        }                                                                                                                         \
    } while (false)

// Works the value out, logs the end with it, and returns it. The log is the last thing that happens: the return that follows is a plain return of
// a value that exists already.
#define LENS_RETURN(level, name, ...)                                                                                             \
    do {                                                                                                                          \
        auto&& lensResult_ = (__VA_ARGS__);                                                                                       \
        LENS_LOG_END(level, name, lensResult_);                                                                                   \
        return static_cast<decltype(lensResult_)>(lensResult_);                                                                   \
    } while (false)

// A return in a function without a result.
#define LENS_RETURN_VOID(level, name)                                                                                             \
    do {                                                                                                                          \
        LENS_LOG_END(level, name);                                                                                                \
        return;                                                                                                                   \
    } while (false)

#define LENS_LOG_CAUGHT(function, message) ::Lens::Internal::Log::caught(function, message)

#else // logging is off: nothing is compiled, nothing is evaluated

#define LENS_LOG_BEGIN(level, name, ...) ((void)0)
#define LENS_LOG_END(level, name, ...) ((void)0)
#define LENS_RETURN(level, name, ...) return __VA_ARGS__
#define LENS_RETURN_VOID(level, name) return
#define LENS_LOG_CAUGHT(function, message) ((void)0)

#endif
