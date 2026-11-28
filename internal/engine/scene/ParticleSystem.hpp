#pragma once

#include <cstdint>
#include <lens/scene/Components.hpp>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <map>
#include <vector>
#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    // One particle as the shader reads it: where it is and how big, and its colour with its opacity. 32 bytes: the instance of a draw.
    struct ParticleInstance {
        Vec4 positionSize; // xyz: where, w: the size across, in metres
        Vec4 color;        // rgb: linear light, a: opacity
    };
    static_assert(sizeof(ParticleInstance) == 32, "a particle is two vec4s in particle.vert");

    // The particles of the scene: every entity with a ParticleEmitter makes, moves and ends its own. It runs once a frame on the engine's thread and touches only what it owns.
    //
    // A particle is a place, a velocity and an age. Each frame, per emitter: the ones alive move (the acceleration and the drag of the emitter, the time of the frame) and age, and the ones that
    // outlived their lifetime go (the last one takes the place of the one that goes); then the emitter makes the particles its rate owes (a share of a particle that is owed carries over to the
    // next frame), each at a random place in the frame, so that a long frame does not make them in a clump. The random numbers come from a generator of the emitter's, seeded by its seed and its entity:
    // the same scene run with the same frames makes the same particles.
    class ParticleSystem : Immovable {
    public:
        explicit ParticleSystem(const SceneImpl& scene);

        // The longest time one frame counts for.
        static constexpr double longestFrame = 0.1;

        // Moves every emitter by `seconds`. An emitter whose entity or part is gone is dropped, with its particles; one that is new is started.
        void update(double seconds);

        // How many particles are alive, in all the emitters, and how many emitters there are.
        [[nodiscard]] size_t aliveCount() const noexcept { return alive_; }
        [[nodiscard]] size_t emitterCount() const noexcept { return emitters_.size(); }

        // One emitter's particles in the list `collect` makes: draw `count` instances from `first`, blended as `blend` says.
        struct Batch {
            ParticleBlend blend;
            uint32_t first;
            uint32_t count;
        };

        // The particles of every emitter that has some, as instances ready to draw, in `instances` (cleared first, and kept in room from one call to the next), and one batch for each emitter in `batches`.
        // The ones that blend by alpha are sorted from the one farthest from `cameraPosition` to the nearest, because what is drawn later covers what was drawn first; the additive ones are left in
        // any order, which is the same in the end.
        void collect(const Vec3& cameraPosition, std::vector<ParticleInstance>& instances, std::vector<Batch>& batches) const;

    private:
        struct Particle {
            Vec3 position;
            Vec3 velocity;
            float age;
            float lifetime;
        };

        // What the system keeps of one emitter between frames.
        struct Emitter {
            ParticleEmitter settings;      // as it was at the last update (the draw reads it)
            std::vector<Particle> particles;
            uint32_t random{1};            // the state of its generator
            double owed{0.0};              // the share of a particle the rate owes, carried to the next frame (a double: a rate of 100 over frames of a tenth must come to 100, not 99.99999)
            double emittedFor{0.0};        // seconds of emitting since it started (for `duration`)
            bool wasEmitting{false};
            bool finished{false};          // a `duration` that has run out
            Vec3 position;                 // where the entity is now
            Vec3 up;                       // its up, length 1: the axis of the cone
            Vec3 right;
            Vec3 forward;
        };

        void advance(Emitter& emitter, float seconds) const;
        void emit(Emitter& emitter, float seconds) const;

        const SceneImpl& scene_;
        std::map<uint32_t, Emitter> emitters_; // by entity: in order, so the draws are always in the same order
        size_t alive_{0};
    };

} // Lens::Internal
