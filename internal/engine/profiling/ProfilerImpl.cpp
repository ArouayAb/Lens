#include "engine/profiling/ProfilerImpl.hpp"

#include <filesystem>
#include <span>
#include <stdexcept>
#include <utility>
#include "util/diagnostics/AllocationCounter.hpp"
#include "util/diagnostics/Errors.hpp"

namespace Lens::Internal {

    ProfilerImpl::ProfilerImpl()
    {
        recording_.reserve(maxScopes);
        finished_.reserve(maxScopes);
        open_.reserve(maxScopes);
        allocationsAtBegin_.reserve(maxScopes);
    }

    double ProfilerImpl::millisecondsNow() const
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - frameStart_).count();
    }

    void ProfilerImpl::configure(size_t historyFrames, double hitchMs)
    {
        history_.setCapacity(historyFrames);
        history_.setHitchThreshold(hitchMs);
    }

    void ProfilerImpl::startFrame(bool enabled)
    {
        enabled_ = enabled;
        recording_.clear();
        open_.clear();
        allocationsAtBegin_.clear();
        droppedInside_ = 0;
        dropped_ = 0;
        frameStart_ = Clock::now();
    }

    void ProfilerImpl::finishFrame(const EngineStats& stats)
    {
        if (!enabled_) {
            finished_.clear();
            finishedDropped_ = 0;
            return;
        }
        const double now = millisecondsNow();
        const uint64_t allocationsNow = allocationTotals().allocations;
        for (size_t i = 0; i < open_.size(); ++i) {
            recording_[open_[i]].durationMs = now - recording_[open_[i]].startMs;
            recording_[open_[i]].allocations = static_cast<uint32_t>(allocationsNow - allocationsAtBegin_[i]);
        }
        open_.clear();
        allocationsAtBegin_.clear();
        droppedInside_ = 0;
        std::swap(recording_, finished_);
        finishedDropped_ = dropped_;
        recording_.clear();
        dropped_ = 0;

        FrameSample sample;
        sample.frame = stats.frame;
        sample.frameMs = now;
        sample.stages = stats.stages;
        sample.gpuMs = stats.gpuPassCount > 0 ? stats.gpuPasses[0].milliseconds : 0.0;
        sample.drawCalls = stats.drawCalls;
        sample.triangles = stats.triangles;
        sample.physics = stats.physics;
        sample.allocations = stats.allocations.allocations;
        sample.allocatedBytes = stats.allocations.bytes;
        sample = history_.add(sample, finished_.data(), finished_.size());
        run_.add(sample, frameStart_, finished_, stats);
    }

    void ProfilerImpl::startRecording(uint32_t warmupFrames)
    {
        thread_.check("Profiler::startRecording");
        run_.start(warmupFrames);
    }

    void ProfilerImpl::stopRecording()
    {
        thread_.check("Profiler::stopRecording");
        run_.stop();
    }

    bool ProfilerImpl::save(const char* directory)
    {
        thread_.check("Profiler::save");
        return guarded(false, [&] {
            if (directory == nullptr || *directory == '\0') throw std::invalid_argument("Profiler::save needs a folder");
            saveProfile(run_, infoProvider_ ? infoProvider_() : ProfileRunInfo{}, std::filesystem::path(directory));
            return true;
        });
    }

    void ProfilerImpl::begin(const char* name)
    {
        if (!enabled_) return;
        if (recording_.size() >= maxScopes) {
            ++dropped_;
            ++droppedInside_;
            return;
        }
        // A scope that did not fit has no scopes of its own inside it either (they would not fit), so a depth never needs the dropped ones.
        ProfileScopeRecord record;
        record.name = name != nullptr ? name : "";
        record.depth = static_cast<uint32_t>(open_.size());
        record.startMs = millisecondsNow();
        open_.push_back(recording_.size());
        allocationsAtBegin_.push_back(allocationTotals().allocations);
        recording_.push_back(record);
    }

    void ProfilerImpl::end()
    {
        if (!enabled_) return;
        if (droppedInside_ > 0) {
            --droppedInside_;
            return;
        }
        if (open_.empty()) return; // an end with no begin (or the frame that began it is over): ignored
        ProfileScopeRecord& record = recording_[open_.back()];
        record.durationMs = millisecondsNow() - record.startMs;
        record.allocations = static_cast<uint32_t>(allocationTotals().allocations - allocationsAtBegin_.back());
        open_.pop_back();
        allocationsAtBegin_.pop_back();
    }

} // Lens::Internal
