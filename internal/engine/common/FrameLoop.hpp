#pragma once

#include <cstdint>
#include <optional>
#include "platform/system/Clock.hpp"

namespace Lens::Internal {

    // The engine's sense of time and of whether to go on: the frame counter, the time since the start, the time the last frame took, and the
    // request to quit. It does not do anything in a frame; the engine decides what happens and in which order.
    class FrameLoop {
    public:
        // With `useFixedTime`, time() is always `fixedTime` (for tests and screenshots, so every run produces the same picture).
        FrameLoop(bool useFixedTime, double fixedTime, double fixedStep = 1.0 / 60.0, int maxFixedSteps = 8) :
            useFixedTime_(useFixedTime), fixedTime_(fixedTime), fixedStep_(fixedStep > 0.0 ? fixedStep : 1.0 / 60.0), maxFixedSteps_(maxFixedSteps > 0 ? maxFixedSteps : 1)
        {
        }

        void requestQuit() { quit_ = true; }
        [[nodiscard]] bool quitRequested() const { return quit_; }

        // How long a fixed step is and how fast the fixed steps run compared with real time (0: not at all). From the settings, before each frame: what is owed
        // already stays owed.
        void setFixedStep(double seconds, double timeScale)
        {
            fixedStep_ = seconds > 0.0 ? seconds : 1.0 / 60.0;
            timeScale_ = timeScale > 0.0 ? timeScale : 0.0;
        }

        // A clock that does not follow the machine: every frame lasts exactly `seconds` (the first one too), and time() is the sum of them. This is how a step of the inspection protocol is made
        // exactly repeatable. Called with nothing, the real clock is used again (time() then jumps back to the clock's own, and the first frame back has a delta of the real time since the last one).
        void setManualDelta(std::optional<double> seconds) { manualDelta_ = seconds && *seconds > 0.0 ? seconds : std::nullopt; }
        [[nodiscard]] std::optional<double> manualDelta() const { return manualDelta_; }

        // A new frame starts: the clock advances. The first frame has a delta time of 0. The time that passed, by the time scale, is added to what is owed to the fixed steps.
        void advance()
        {
            const double real = clock_.tick(); // always read, so that the real clock is up to date when it is used again
            if (manualDelta_) {
                deltaTime_ = *manualDelta_;
                manualTime_ += deltaTime_;
                time_ = useFixedTime_ ? fixedTime_ : manualTime_;
            } else {
                deltaTime_ = real;
                time_ = useFixedTime_ ? fixedTime_ : clock_.elapsed();
            }
            owed_ += deltaTime_ * timeScale_;
        }

        // How many fixed steps this frame has to run to catch up (at most the most there may be: when more time is owed than that, the rest is let go, so
        // a game that cannot keep up runs slower instead of spending ever more time catching up). Takes them off what is owed: call it once a frame.
        [[nodiscard]] int takeFixedSteps()
        {
            int steps = static_cast<int>(owed_ / fixedStep_);
            if (steps > maxFixedSteps_) {
                steps = maxFixedSteps_;
                owed_ = 0.0;
            } else {
                owed_ -= static_cast<double>(steps) * fixedStep_;
            }
            return steps;
        }
        [[nodiscard]] double fixedStep() const { return fixedStep_; } // seconds in a fixed step
        // How far the time that is owed is into the next fixed step, from 0 to 1: after the steps of a frame, what part of a step the pictures are past the last one.
        [[nodiscard]] float fixedAlpha() const { return static_cast<float>(owed_ >= fixedStep_ ? 1.0 : owed_ / fixedStep_); }

        // The frame is complete.
        void finishFrame() { ++frameCount_; }

        [[nodiscard]] double time() const { return time_; }           // seconds since the engine started
        [[nodiscard]] double deltaTime() const { return deltaTime_; } // seconds the last frame took
        [[nodiscard]] uint64_t frameCount() const { return frameCount_; }

    private:
        bool useFixedTime_;
        double fixedTime_;
        double fixedStep_;
        int maxFixedSteps_;
        double timeScale_{1.0};
        double owed_{0.0};  // seconds that have passed and not been given to fixed steps yet
        Clock clock_;
        bool quit_{false};
        std::optional<double> manualDelta_;
        double manualTime_{0.0};
        double time_{0.0};
        double deltaTime_{0.0};
        uint64_t frameCount_{0};
    };

} // Lens::Internal
