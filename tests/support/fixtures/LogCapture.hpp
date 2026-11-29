#pragma once

// Collects the lines of the engine's log while a test runs (through the log's tap), so that a test can say that a failure was told with its reason, and that a success was not. Only in a build with logging (Debug,
// and the builds that have the inspection server): without it a test that uses this is left out with `#if LENS_LOGGING`.
#include "util/diagnostics/Log.hpp"

#if LENS_LOGGING

#include <initializer_list>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace LensTest {

    class LogCapture {
    public:
        struct Line {
            Lens::Internal::Log::Level level;
            std::string text;
        };

        // Collects the lines of `lowest` and above until it goes out of scope.
        explicit LogCapture(Lens::Internal::Log::Level lowest = Lens::Internal::Log::Level::warn)
        {
            Lens::Internal::Log::setTap([this](Lens::Internal::Log::Level level, std::string_view text) {
                const std::lock_guard<std::mutex> lock(mutex_);
                lines_.push_back({level, std::string(text)});
            }, lowest);
        }
        ~LogCapture() { Lens::Internal::Log::setTap({}, Lens::Internal::Log::Level::off); }
        LogCapture(const LogCapture&) = delete;
        LogCapture& operator=(const LogCapture&) = delete;

        [[nodiscard]] std::vector<Line> lines() const
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            return lines_;
        }
        // Whether a line holds all of these texts (the name of the thing and the reason).
        [[nodiscard]] bool has(std::initializer_list<std::string_view> texts) const
        {
            for (const Line& line : lines()) {
                bool all = true;
                for (const std::string_view text : texts) all = all && line.text.find(text) != std::string::npos;
                if (all) return true;
            }
            return false;
        }
        void clear()
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            lines_.clear();
        }

    private:
        mutable std::mutex mutex_;
        std::vector<Line> lines_;
    };

} // namespace LensTest

#endif
