#pragma once

#include <cstddef>
#include <cstdint>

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
// It is a developer tool, switched by settings().developer.profiler (off by default). Off, a scope costs one test and nothing is recorded. Like everything
// in Lens, a scope is begun and ended on the thread that made the engine.

namespace Lens {

    // One timed scope of a frame. The list is in the order the scopes began, so a scope is followed by the scopes inside it, which have a larger depth.
    struct ProfileScopeRecord {
        const char* name = ""; // the text given to begin(); it must live as long as the engine does, so use a string literal
        uint32_t depth = 0;    // 0 for a scope that is not inside another
        double startMs = 0.0;  // when it began, in milliseconds from the start of the frame
        double durationMs = 0.0;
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

        // The most scopes a frame records.
        static constexpr size_t maxScopes = 4096;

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
