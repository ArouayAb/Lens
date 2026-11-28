#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include "zoom/server/session/InspectMode.hpp"

namespace Zoom {

    // Whether the engine is running by itself, held at a frame boundary, or running a number of frames for a client and then holding.
    enum class RunMode { Running, Paused, Stepping };
    [[nodiscard]] const char* runModeName(RunMode mode) noexcept;

    // The state of the session that a client controls: running, paused or stepping, the seed, and the clock. It decides what the engine does at the start of every frame and nothing else: it knows
    // no socket, no connection and no engine, so every rule of pausing and stepping is tested without them. It is used only on the engine's thread (the methods run there).
    class Session {
    public:
        [[nodiscard]] RunMode mode() const noexcept { return mode_; }
        [[nodiscard]] uint64_t seed() const noexcept { return seed_; }
        void setSeed(uint64_t seed) noexcept { seed_ = seed; }

        // How much the inspector does (Armed until a client chooses another).
        [[nodiscard]] InspectMode inspectMode() const noexcept { return inspectMode_; }
        void setInspectMode(InspectMode mode) noexcept { inspectMode_ = mode; }

        // The clock a client asked for: a delta in seconds for every frame (exact repeatability), or none for the machine's real clock.
        [[nodiscard]] std::optional<double> fixedDelta() const noexcept { return fixedDelta_; }
        void setFixedDelta(std::optional<double> seconds) noexcept { fixedDelta_ = seconds; }

        // Hold the engine at the next frame start. Refused (false) while a step is running: it ends first, or is cancelled.
        bool pause() noexcept;
        // Let the engine run by itself. Refused (false) while a step is running.
        bool run() noexcept;

        // Run `frames` frames from `startFrame`, then hold. Only from Paused (false otherwise, and for no frames). `owner` is whatever the caller needs to answer the request when the step ends,
        // and `cancelled` is the flag of the request (the session keeps its own share, so it stays valid when the client and its connection are gone).
        bool step(uint64_t startFrame, uint64_t frames, uint64_t owner, std::shared_ptr<const std::atomic<bool>> cancelled) noexcept;

        // What the engine does now, asked at the start of every frame with the number of the frame about to begin.
        struct Tick {
            enum class Kind {
                Proceed,       // run the frame
                Hold,          // wait: paused
                StepFinished,  // the step's frames are all done: answer its request; the session is paused
                StepCancelled, // the client cancelled it (`framesDone` frames ran): answer its request; the session is paused
            };
            Kind kind{Kind::Proceed};
            uint64_t owner{0};      // the `owner` given to step(), for StepFinished and StepCancelled, and for progress
            uint64_t framesDone{0}; // frames of the step that have run
            uint64_t framesTotal{0};
            bool progress{false};   // a long step says how far it is (with Proceed): send an event
        };
        [[nodiscard]] Tick atFrameStart(uint64_t frame) noexcept;

        // How many frames between two progress events of a long step, and how long a step must be to have any.
        static constexpr uint64_t progressEvery = 30;
        static constexpr uint64_t progressFrom = 60;

    private:
        RunMode mode_{RunMode::Running};
        InspectMode inspectMode_{InspectMode::Armed};
        uint64_t seed_{0};
        std::optional<double> fixedDelta_;
        uint64_t stepStart_{0};
        uint64_t stepFrames_{0};
        uint64_t stepOwner_{0};
        std::shared_ptr<const std::atomic<bool>> stepCancelled_;
    };

} // Zoom
