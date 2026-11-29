#pragma once

#include <chrono>
#include <functional>
#include <lens/profiling/Profiler.hpp>
#include <memory>
#include <optional>
#include <vector>
#include "engine/profiling/FrameHistory.hpp"
#include "engine/profiling/ProfileExport.hpp"
#include "engine/profiling/RunRecorder.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // The scoped timers behind Engine::profiler(), over the telemetry core (docs/telemetry.md): a scope is a span on a topic named after it (registered the first time the name is seen, and kept), the spans of a
    // frame are kept by the core's store, and this class reads them back when the frame ends, as a sink, to make the list a reader sees (scopes()), the history with its hitches (FrameHistory) and the recording of
    // a run (RunRecorder). Nothing else keeps scopes: the list a reader sees is rebuilt from the store each frame, and the other two keep what they were made to keep.
    //
    // The profiler turns the topics it made on or off with its setting (they are pinned, so the engine's inspection mode does not move them), and it drives the core's frames: startFrame begins one, finishFrame ends it.
    // Used alone (the unit tests) it has a core of its own. When it is off, begin() and end() return at once. Switching it on or off takes effect when the next frame starts, so a frame never holds half of a pair of begin and end.
    class ProfilerImpl final : public Profiler, private Sink {
    public:
        ProfilerImpl();
        explicit ProfilerImpl(Telemetry& core);
        ~ProfilerImpl() override;
        ProfilerImpl(const ProfilerImpl&) = delete;
        ProfilerImpl& operator=(const ProfilerImpl&) = delete;

        // What a saved run says about where it comes from (the engine's version, the GPU, the settings in force). Asked when saving.
        void setInfoProvider(std::function<ProfileRunInfo()> provider) { infoProvider_ = std::move(provider); }

        // How many frames the history keeps and what a hitch is (see DeveloperSettings::historyFrames and hitchMs). Cheap to call every frame.
        void configure(size_t historyFrames, double hitchMs);

        // A frame starts: `enabled` is whether it is recorded. Whatever the last frame left open is dropped.
        // `frame` is the number the core gives the frame (the engine's frame counter, so that what the topics say is by the frame numbers a client knows); without one, the profiler counts its own.
        void startFrame(bool enabled, std::optional<uint64_t> frame = std::nullopt);
        // The frame is complete: its scopes are what scopes() returns now. Scopes still open end here. The frame goes into the history with its time (from
        // startFrame to now) and the figures of `stats`, which are what the engine measured for this frame.
        void finishFrame(const EngineStats& stats = {});

        // A scope that was timed by something else: it is in the frame like one made with begin and end (at depth 0, with this start in milliseconds from the start of the frame). For the work that happens before the
        // frame begins, such as the inspection point, whose time is measured by the inspector. Does nothing while the profiler is off.
        void recordScope(const char* name, double startMs, double durationMs);

        [[nodiscard]] bool enabled() const override { return enabled_; }
        void begin(const char* name) override;
        void end() override;
        [[nodiscard]] size_t scopeCount() const override { return finished_.size(); }
        [[nodiscard]] const ProfileScopeRecord* scopes() const override { return finished_.data(); }
        [[nodiscard]] uint32_t droppedScopes() const override { return finishedDropped_; }
        [[nodiscard]] size_t historyCount() const override { return history_.count(); }
        [[nodiscard]] const FrameSample& historyAt(size_t index) const override { return history_.at(index); }
        [[nodiscard]] double hitchThresholdMs() const override { return history_.hitchThresholdMs(); }
        [[nodiscard]] size_t hitchCount() const override { return history_.hitchCount(); }
        [[nodiscard]] const HitchCapture& hitchAt(size_t index) const override { return history_.hitch(index); }
        void startRecording(uint32_t warmupFrames) override;
        void stopRecording() override;
        [[nodiscard]] bool isRecording() const override { return run_.recording(); }
        [[nodiscard]] uint32_t recordedFrames() const override { return static_cast<uint32_t>(run_.frameCount()); }
        bool save(const char* directory) override;

    private:
        using Clock = std::chrono::steady_clock;

        // A scope that has begun and not ended. `topic` is null for a scope that was not recorded (it did not fit, or its name was refused), so that its end is matched.
        struct OpenScope {
            Topic* topic{nullptr};
            FrameStore::SpanToken token{};
            uint64_t allocationsAtBegin{0};
            uint64_t bookkeepingAtBegin{0};
        };
        // The topic of a scope name. The cache is keyed by the address of the text (a string literal has one), so a scope costs a probe and not a string comparison; a refused name is cached as null, so it is said once in the log (while the cache has room: 768 different addresses).
        struct CacheEntry {
            const char* key{nullptr};
            Topic* topic{nullptr};
        };
        static constexpr size_t cacheSize = 1024; // a power of two
        static constexpr size_t cacheFill = cacheSize * 3 / 4;

        [[nodiscard]] double millisecondsNow() const;
        [[nodiscard]] Topic* topicFor(const char* name);
        [[nodiscard]] Topic* registerScope(const char* name);
        void reserveAndJoin();
        [[nodiscard]] Topic& makeTopic(const char* name);
        void pinTopics(bool enabled);
        [[nodiscard]] uint64_t allocationsInside(const OpenScope& scope, uint64_t allocationsNow) const;
        void endOpenScopes();
        // The sink: the core's frame has ended; make what readers see from it.
        void frameEnded(const FrameStore::FrameView& frame) override;
        void clearView();

        std::unique_ptr<Telemetry> ownedCore_; // first: made before core_ refers to it
        Telemetry& core_;
        Topic* unnamed_{nullptr};              // the topic of a null name, shown with an empty one
        std::vector<Topic*> topics_;           // the topics made here, to pin them together
        std::vector<CacheEntry> cache_;
        size_t cached_{0};
        bool enabled_{false};
        bool started_{false};
        uint64_t frameNumber_{0};
        Clock::time_point frameStart_{};
        double frameMs_{0.0};                  // what the frame took, for the sample the sink makes
        EngineStats stats_;                    // what the engine measured, for the same
        std::vector<OpenScope> open_;
        uint64_t bookkeeping_{0};              // allocations made by the profiler itself (making a topic), which no scope is charged with
        uint32_t scopesThisFrame_{0};
        uint32_t droppedInside_{0};            // scopes that did not fit and are still open, so that their ends are matched
        uint32_t dropped_{0};                  // scopes of this frame that did not fit
        std::vector<ProfileScopeRecord> finished_; // what a reader sees: the scopes of the last frame that finished, made from the store
        uint32_t finishedDropped_{0};
        FrameHistory history_;
        RunRecorder run_;
        std::function<ProfileRunInfo()> infoProvider_;
        ThreadGuard thread_; // the recording and saving are called from the engine's thread
    };

} // Lens::Internal
