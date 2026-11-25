#pragma once

#include <cstdint>
#include "platform/Clock.hpp"
#include "util/Log.hpp"

namespace Lens::Internal {

    // The engine's sense of time and of whether to go on: the frame counter, the time since the start, the time the last frame took, and the
    // request to quit. It does not do anything in a frame; the engine decides what happens and in which order.
    class FrameLoop {
    public:
        // With `useFixedTime`, time() is always `fixedTime` (for tests and screenshots, so every run produces the same picture).
        FrameLoop(bool useFixedTime, double fixedTime) : useFixedTime_(useFixedTime), fixedTime_(fixedTime) {}

        void requestQuit() { quit_ = true; }
        [[nodiscard]] bool quitRequested() const { return quit_; }

        // A new frame starts: the clock advances. The first frame has a delta time of 0.
        void advance()
        {
            LENS_LOG_BEGIN(trace, "FrameLoop::advance");
            deltaTime_ = clock_.tick();
            time_ = useFixedTime_ ? fixedTime_ : clock_.elapsed();
            LENS_LOG_END(trace, "FrameLoop::advance");
        }

        // The frame is complete.
        void finishFrame() { ++frameCount_; }

        [[nodiscard]] double time() const { return time_; }           // seconds since the engine started
        [[nodiscard]] double deltaTime() const { return deltaTime_; } // seconds the last frame took
        [[nodiscard]] uint64_t frameCount() const { return frameCount_; }

    private:
        bool useFixedTime_;
        double fixedTime_;
        Clock clock_;
        bool quit_{false};
        double time_{0.0};
        double deltaTime_{0.0};
        uint64_t frameCount_{0};
    };

} // Lens::Internal
