#include "inspect/session/Session.hpp"

namespace Lens::Internal::Inspect {

    const char* runModeName(RunMode mode) noexcept
    {
        switch (mode) {
            case RunMode::Running: return "running";
            case RunMode::Paused: return "paused";
            case RunMode::Stepping: return "stepping";
        }
        return "running";
    }

    bool Session::pause() noexcept
    {
        if (mode_ == RunMode::Stepping) return false;
        mode_ = RunMode::Paused;
        return true;
    }

    bool Session::run() noexcept
    {
        if (mode_ == RunMode::Stepping) return false;
        mode_ = RunMode::Running;
        return true;
    }

    bool Session::step(uint64_t startFrame, uint64_t frames, uint64_t owner, std::shared_ptr<const std::atomic<bool>> cancelled) noexcept
    {
        if (mode_ != RunMode::Paused || frames == 0) return false;
        mode_ = RunMode::Stepping;
        stepStart_ = startFrame;
        stepFrames_ = frames;
        stepOwner_ = owner;
        stepCancelled_ = std::move(cancelled);
        return true;
    }

    Session::Tick Session::atFrameStart(uint64_t frame) noexcept
    {
        Tick tick;
        if (mode_ == RunMode::Running) return tick;
        if (mode_ == RunMode::Paused) {
            tick.kind = Tick::Kind::Hold;
            return tick;
        }
        tick.owner = stepOwner_;
        tick.framesTotal = stepFrames_;
        tick.framesDone = frame >= stepStart_ ? frame - stepStart_ : 0;
        if (stepCancelled_ && stepCancelled_->load()) {
            mode_ = RunMode::Paused;
            tick.kind = Tick::Kind::StepCancelled;
            stepCancelled_.reset();
        } else if (tick.framesDone >= stepFrames_) {
            mode_ = RunMode::Paused;
            tick.kind = Tick::Kind::StepFinished;
            stepCancelled_.reset();
        } else {
            tick.progress = stepFrames_ >= progressFrom && tick.framesDone > 0 && tick.framesDone % progressEvery == 0;
        }
        return tick;
    }

} // Lens::Internal::Inspect
