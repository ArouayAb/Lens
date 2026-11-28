#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/profiling/Stats.hpp>

// Scoped timers: they say where the CPU time of a frame went, down to the parts of a stage that Engine::stats() only shows as one number. The engine
// puts a scope around its own work (the physics step, the entities' hooks, the passes it records), and a game can put its own around its own code; the
// scopes nest, and each frame has a list of them. Read the list of the last finished frame from Engine::profiler().
//
//     void Climber::onUpdate()
//     {
//         LENS_PROFILE(profiler(), "Climber: find a handhold");   // the scope ends where the block ends
//         ...
//     }
//
// The profiler also remembers the numbers of the last frames (history) and keeps the scopes of the frames around a **hitch**: a frame much slower than
// the ones before it. That is how to find the one slow frame of a long run.
//
// It is a developer tool, switched by settings().developer.profiler (off by default). Off, a scope costs one test and nothing is recorded. Like everything
// in Lens, a scope is begun and ended on the thread that made the engine.

namespace Lens {

    // One timed scope of a frame. The list is in the order the scopes began, so a scope is followed by the scopes inside it, which have a larger depth.
    struct ProfileScopeRecord {
        const char* name = ""; // the text given to begin(); it must live as long as the engine does, so use a string literal
        uint32_t depth = 0;    // 0 for a scope that is not inside another
        double startMs = 0.0;  // when it began, in milliseconds from the start of the frame
        double durationMs = 0.0;
        uint32_t allocations = 0; // allocations made inside it, when this build counts them (see AllocationStats); 0 otherwise
    };

    // What one frame cost, in short. The history keeps one for each of the last settings().developer.historyFrames frames.
    struct FrameSample {
        uint64_t frame = 0;       // the number of the frame (EngineStats::frame when it was complete)
        double frameMs = 0.0;     // from the start of Engine::beginFrame to the end of Engine::endFrame: your code in between and the wait for vsync count
        StageTimes stages;        // the same split as EngineStats::stages
        double gpuMs = 0.0;       // GPU time of a frame a little older than this one (see EngineStats::gpuPasses); 0 if the GPU cannot measure
        uint32_t drawCalls = 0;
        uint64_t triangles = 0;
        PhysicsStats physics;
        uint64_t allocations = 0;     // allocations in the frame, when this build counts them (see AllocationStats)
        uint64_t allocatedBytes = 0;
        uint32_t scopeCount = 0;  // how many scopes the frame had (they are kept only for the frames of a hitch)
        bool hitch = false;       // this frame was a hitch
    };

    // A frame of a hitch capture: its numbers and its scopes.
    struct CapturedFrame {
        FrameSample sample;
        const ProfileScopeRecord* scopes = nullptr; // sample.scopeCount of them
    };

    // A hitch, with the frames around it, oldest first: up to Profiler::contextFrames before the slow frame, the slow frame, and up to contextFrames after it
    // (a second hitch within those joins the same capture, so frames[i].sample.hitch tells which are slow). The first slow frame is frames[hitchIndex].
    struct HitchCapture {
        uint64_t frame = 0;       // the first slow frame
        double frameMs = 0.0;     // how long it took
        double thresholdMs = 0.0; // what was slow enough to count as a hitch when it happened
        uint32_t frameCount = 0;
        const CapturedFrame* frames = nullptr;
        uint32_t hitchIndex = 0;
    };

    class Profiler {
    public:
        // Whether scopes are being recorded (settings().developer.profiler). It changes only between frames.
        [[nodiscard]] virtual bool enabled() const = 0;

        // Begins a scope, and ends the innermost one that is open. They must match, and a scope must end in the frame it began in; prefer ProfileScope
        // or LENS_PROFILE, which do it for you. A scope begun when the frame already holds maxScopes of them is not recorded, but is still counted in
        // droppedScopes().
        virtual void begin(const char* name) = 0;
        virtual void end() = 0;

        // The scopes of the last frame that finished (the frame that is running is not complete yet). The pointer stays valid until the next frame
        // finishes. Empty while the profiler is off.
        [[nodiscard]] virtual size_t scopeCount() const = 0;
        [[nodiscard]] virtual const ProfileScopeRecord* scopes() const = 0;
        // How many scopes of that frame did not fit and were left out (0 unless a frame has more than maxScopes).
        [[nodiscard]] virtual uint32_t droppedScopes() const = 0;

        // --- The last frames, and the hitches among them -------------------------------------------------------------
        // Recorded while the profiler is on. A frame is a hitch when it took longer than settings().developer.hitchMs, or, when that is 0, more than twice what
        // the last frames usually took (their median) and at least 8 ms; none are found in the first 30 frames. The references stay valid until the next
        // frame finishes.
        // The history, oldest first: historyAt(0) is the oldest frame still kept, and historyAt(historyCount() - 1) the last one.
        [[nodiscard]] virtual size_t historyCount() const = 0;
        [[nodiscard]] virtual const FrameSample& historyAt(size_t index) const = 0; // index must be less than historyCount()
        // What a frame has to exceed to be a hitch right now, in milliseconds (settings().developer.hitchMs, or what the engine worked out from the last frames;
        // 0 before it has seen enough frames).
        [[nodiscard]] virtual double hitchThresholdMs() const = 0;
        // The hitches found, oldest first. Only the last maxHitches are kept.
        [[nodiscard]] virtual size_t hitchCount() const = 0;
        [[nodiscard]] virtual const HitchCapture& hitchAt(size_t index) const = 0; // index must be less than hitchCount()

        // --- Recording a whole run, and saving it -------------------------------------------------------------------
        // The history above only holds the last frames. To keep every frame of a run (a benchmark, a long test), start a recording: from then on, each frame
        // that the profiler records (it must be on: settings().developer.profiler) is kept with all its scopes, after the first `warmupFrames` of them,
        // which are skipped because the start of a program is not typical. A recording stops by itself at maxRecordedFrames. Starting again throws the earlier
        // recording away.
        virtual void startRecording(uint32_t warmupFrames) = 0;
        virtual void stopRecording() = 0;
        [[nodiscard]] virtual bool isRecording() const = 0;
        [[nodiscard]] virtual uint32_t recordedFrames() const = 0; // the frames kept so far (not the warm-up ones)

        // Writes what was recorded into a folder (made if it is not there), as three files:
        //   frames.csv    one row for each frame: its time, the stages, the GPU time, draw calls, triangles, the physics
        //   trace.json    every scope of every frame, in the Chrome trace format: open it in https://ui.perfetto.dev or chrome://tracing
        //   summary.json  the run in a few numbers (average, 1% and 0.1% lows, the worst frame, peak memory, the time of every scope) with the version, the
        //                 GPU and the settings, so that two runs can be compared
        // Returns false, and sets Lens::lastError(), if nothing was recorded or a file cannot be written.
        virtual bool save(const char* directory) = 0;

        // The most scopes a frame records, and the most frames a recording keeps.
        static constexpr size_t maxScopes = 4096;
        static constexpr size_t maxRecordedFrames = 36000;
        // How many hitches are kept, and how many frames before and after the slow one.
        static constexpr size_t maxHitches = 16;
        static constexpr size_t contextFrames = 5;

    protected:
        ~Profiler() = default;
    };

    // Times the block it is in: begins a scope when it is made and ends it when it goes away. A null profiler does nothing.
    class ProfileScope {
    public:
        ProfileScope(Profiler* profiler, const char* name) : profiler_(profiler != nullptr && profiler->enabled() ? profiler : nullptr)
        {
            if (profiler_ != nullptr) profiler_->begin(name);
        }
        ProfileScope(Profiler& profiler, const char* name) : ProfileScope(&profiler, name) {}
        ~ProfileScope()
        {
            if (profiler_ != nullptr) profiler_->end();
        }
        ProfileScope(const ProfileScope&) = delete;
        ProfileScope& operator=(const ProfileScope&) = delete;

    private:
        Profiler* profiler_; // null when nothing was begun, so the end matches
    };

} // Lens

#define LENS_PROFILE_JOIN_(a, b) a##b
#define LENS_PROFILE_NAME_(a, b) LENS_PROFILE_JOIN_(a, b)
// Times the rest of the block: LENS_PROFILE(engine->profiler(), "name") or, in an entity, LENS_PROFILE(profiler(), "name").
#define LENS_PROFILE(profiler, name) ::Lens::ProfileScope LENS_PROFILE_NAME_(lensProfileScope_, __LINE__)((profiler), (name))
