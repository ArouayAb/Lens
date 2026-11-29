#include "engine/profiling/ProfilerImpl.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <utility>
#include "util/diagnostics/AllocationCounter.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        // The core of a profiler used alone: room for the most scopes a frame records, twice over, and the few frames the sink needs. The engine's own core is bigger and shared.
        constexpr size_t ownCoreSignals = Profiler::maxScopes * 2;
        constexpr size_t ownCoreFrames = 4;
        constexpr const char* scopeOwner = "profiler";
        constexpr const char* unnamedScope = "(unnamed scope)";
        constexpr uint64_t pointerHashMultiplier = 0x9E3779B97F4A7C15ull; // the golden ratio: spreads addresses that differ by a few bytes
        constexpr unsigned pointerHashShift = 32;                         // the well-mixed upper bits of the product

        TelemetryLimits ownCoreLimits()
        {
            TelemetryLimits limits;
            limits.storeBytes = ownCoreSignals * sizeof(Signal);
            limits.storedFrames = ownCoreFrames;
            return limits;
        }

    } // namespace

    ProfilerImpl::ProfilerImpl() : ownedCore_(std::make_unique<Telemetry>(ownCoreLimits())), core_(*ownedCore_)
    {
        reserveAndJoin();
    }

    ProfilerImpl::ProfilerImpl(Telemetry& core) : core_(core)
    {
        reserveAndJoin();
    }

    // Everything a steady frame needs is reserved here, so that it allocates nothing; then the profiler reads the core's frames.
    void ProfilerImpl::reserveAndJoin()
    {
        cache_.resize(cacheSize);
        topics_.reserve(TopicRegistry::maxTopics);
        open_.reserve(maxScopes);
        finished_.reserve(maxScopes);
        core_.addSink(*this);
    }

    ProfilerImpl::~ProfilerImpl()
    {
        core_.removeSink(*this);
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

    // --- The topic of a scope name ---

    Topic& ProfilerImpl::makeTopic(const char* name)
    {
        Topic& topic = core_.topics().add({name, SignalKind::Span, scopeOwner, TelemetryMode::Armed, false, enabled_ ? TelemetryMode::Armed : TelemetryMode::Off, unitMilliseconds});
        topics_.push_back(&topic);
        return topic;
    }

    // The topic of a name seen for the first time, or null when the core refuses it. A scope with no name has a topic of its own, which is shown with an empty name; no other scope may take that topic's name.
    Topic* ProfilerImpl::registerScope(const char* name)
    {
        try {
            if (name == nullptr || *name == '\0') {
                if (unnamed_ == nullptr) unnamed_ = &makeTopic(unnamedScope);
                return unnamed_;
            }
            Topic* topic = core_.topics().find(name);
            if (topic == nullptr) topic = &makeTopic(name);
            return topic == unnamed_ ? nullptr : topic;
        } catch (const std::invalid_argument& error) {
            LENS_LOG(warn, "Profiler: the scope '{}' is not recorded: {}", name != nullptr ? name : "", error.what());
            return nullptr;
        }
    }

    Topic* ProfilerImpl::topicFor(const char* name)
    {
        const char* key = name != nullptr ? name : "";
        const size_t mask = cache_.size() - 1;
        size_t slot = static_cast<size_t>((reinterpret_cast<uintptr_t>(key) * pointerHashMultiplier) >> pointerHashShift) & mask;
        while (cache_[slot].key != nullptr) {
            if (cache_[slot].key == key) return cache_[slot].topic;
            slot = (slot + 1) & mask;
        }
        const uint64_t before = allocationTotals().allocations;
        Topic* topic = registerScope(name);
        bookkeeping_ += allocationTotals().allocations - before;
        if (cached_ < cacheFill) {
            cache_[slot] = {key, topic}; // a refused name is kept too, so that it is said once
            ++cached_;
        }
        return topic;
    }

    // The profiler's setting turns its topics on and off, whatever mode the engine is in; it takes effect when the core's next frame begins.
    void ProfilerImpl::pinTopics(bool enabled)
    {
        const TelemetryMode mode = enabled ? TelemetryMode::Armed : TelemetryMode::Off;
        for (const Topic* topic : topics_) core_.pinTopic(topic->name(), mode);
    }

    // --- The frame ---

    void ProfilerImpl::startFrame(bool enabled, std::optional<uint64_t> frame)
    {
        if (enabled != enabled_) pinTopics(enabled);
        enabled_ = enabled;
        open_.clear();
        scopesThisFrame_ = 0;
        droppedInside_ = 0;
        dropped_ = 0;
        started_ = true;
        frameStart_ = Clock::now();
        frameNumber_ = frame.value_or(frameNumber_);
        core_.beginFrame(frameNumber_++);
    }

    // What was allocated since the scope began, without what the profiler allocated for itself in the meantime.
    uint64_t ProfilerImpl::allocationsInside(const OpenScope& scope, uint64_t allocationsNow) const
    {
        return allocationsNow - scope.allocationsAtBegin - (bookkeeping_ - scope.bookkeepingAtBegin);
    }

    void ProfilerImpl::endOpenScopes()
    {
        const uint64_t allocationsNow = allocationTotals().allocations;
        for (auto scope = open_.rbegin(); scope != open_.rend(); ++scope) {
            if (scope->topic != nullptr) scope->topic->endSpan(scope->token, allocationsInside(*scope, allocationsNow));
        }
        open_.clear();
        droppedInside_ = 0;
    }

    void ProfilerImpl::clearView()
    {
        finished_.clear();
        finishedDropped_ = 0;
    }

    void ProfilerImpl::finishFrame(const EngineStats& stats)
    {
        if (!started_) {
            clearView();
            return;
        }
        started_ = false;
        if (enabled_) endOpenScopes();
        frameMs_ = millisecondsNow();
        stats_ = stats;
        core_.endFrame(); // the sink (frameEnded) makes what readers see
    }

    // The core's frame has ended: read the spans back. A profiler that is off leaves nothing to read and records nothing.
    void ProfilerImpl::frameEnded(const FrameStore::FrameView& frame)
    {
        if (!enabled_) {
            clearView();
            return;
        }
        finished_.clear();
        uint32_t beyond = 0;
        for (size_t i = 0; i < frame.size(); ++i) {
            const Signal& signal = frame[i];
            if (signal.kind != SignalKind::Span) continue;
            if (finished_.size() >= maxScopes) {
                ++beyond;
                continue;
            }
            const Topic& topic = core_.topics().at(signal.topic);
            finished_.push_back({&topic == unnamed_ ? "" : topic.name().c_str(), signal.depth, signal.first, signal.second, static_cast<uint32_t>(signal.record.subject)});
        }
        finishedDropped_ = dropped_ + beyond;

        FrameSample sample;
        sample.frame = stats_.frame;
        sample.frameMs = frameMs_;
        sample.stages = stats_.stages;
        sample.gpuMs = stats_.gpuPassCount > 0 ? stats_.gpuPasses[0].milliseconds : 0.0;
        sample.drawCalls = stats_.drawCalls;
        sample.triangles = stats_.triangles;
        sample.physics = stats_.physics;
        sample.allocations = stats_.allocations.allocations;
        sample.allocatedBytes = stats_.allocations.bytes;
        sample = history_.add(sample, finished_.data(), finished_.size());
        run_.add(sample, frameStart_, finished_, stats_);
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

    // --- The scopes ---

    void ProfilerImpl::begin(const char* name)
    {
        if (!enabled_) return;
        if (scopesThisFrame_ >= maxScopes) {
            ++dropped_;
            ++droppedInside_;
            return;
        }
        ++scopesThisFrame_;
        Topic* topic = topicFor(name);
        FrameStore::SpanToken token;
        if (topic != nullptr && topic->on()) token = topic->beginSpan();
        if (token.sequence == FrameStore::noSequence) {
            ++dropped_; // refused, or the store had no room: the scope is not recorded, but its end is matched
            open_.push_back({});
            return;
        }
        open_.push_back({topic, token, allocationTotals().allocations, bookkeeping_});
    }

    void ProfilerImpl::recordScope(const char* name, double startMs, double durationMs)
    {
        if (!enabled_) return;
        if (scopesThisFrame_ >= maxScopes) {
            ++dropped_;
            return;
        }
        Topic* topic = topicFor(name);
        if (topic == nullptr || !topic->on()) {
            ++dropped_;
            return;
        }
        ++scopesThisFrame_;
        topic->addSpan(startMs, durationMs, 0);
    }

    void ProfilerImpl::end()
    {
        if (!enabled_) return;
        if (droppedInside_ > 0) {
            --droppedInside_;
            return;
        }
        if (open_.empty()) return; // an end with no begin (or the frame that began it is over): ignored
        const OpenScope scope = open_.back();
        open_.pop_back();
        if (scope.topic != nullptr) scope.topic->endSpan(scope.token, allocationsInside(scope, allocationTotals().allocations));
    }

} // Lens::Internal
