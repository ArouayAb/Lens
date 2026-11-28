#include "engine/scene/ParticleSystem.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Lens::Internal {

    namespace {

        // A generator that is quick and small (xorshift32): not for anything that needs good random numbers, only for a spread of dots.
        uint32_t next(uint32_t& state)
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }

        // A number from 0 up to (but not including) 1.
        float unit(uint32_t& state)
        {
            return static_cast<float>(next(state) >> 8) * (1.0f / 16777216.0f);
        }

        float between(uint32_t& state, float low, float high)
        {
            return low + (high - low) * unit(state);
        }

        // The state a generator starts from: never 0 (which it would stay at), and different for every entity even with the same seed.
        uint32_t seedOf(uint32_t seed, uint32_t entity)
        {
            const uint32_t mixed = seed * 2654435761u ^ (entity + 1u) * 40503u;
            return mixed == 0 ? 0x9E3779B9u : mixed;
        }

        Color mix(const Color& a, const Color& b, float t)
        {
            return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
        }

        // The numbers of an emitter as the system works with them: never negative or backwards, whatever the game wrote.
        void clean(ParticleEmitter& emitter)
        {
            const auto finite = [](float value, float fallback) { return std::isfinite(value) ? value : fallback; };
            emitter.rate = std::max(finite(emitter.rate, 0.0f), 0.0f);
            emitter.duration = std::max(finite(emitter.duration, 0.0f), 0.0f);
            emitter.maxParticles = std::clamp<uint32_t>(emitter.maxParticles, 1, maxParticlesPerEmitter);
            emitter.lifetimeMin = std::max(finite(emitter.lifetimeMin, 0.5f), 0.001f);
            emitter.lifetimeMax = std::max(finite(emitter.lifetimeMax, 0.5f), emitter.lifetimeMin);
            emitter.speedMin = std::max(finite(emitter.speedMin, 0.0f), 0.0f);
            emitter.speedMax = std::max(finite(emitter.speedMax, 0.0f), emitter.speedMin);
            emitter.spread = std::clamp(finite(emitter.spread, 0.0f), 0.0f, 180.0f);
            emitter.drag = std::max(finite(emitter.drag, 0.0f), 0.0f);
            emitter.sizeStart = std::max(finite(emitter.sizeStart, 0.0f), 0.0f);
            emitter.sizeEnd = std::max(finite(emitter.sizeEnd, 0.0f), 0.0f);
            for (float* value : {&emitter.acceleration.x, &emitter.acceleration.y, &emitter.acceleration.z}) *value = finite(*value, 0.0f);
        }

    } // namespace

    ParticleSystem::ParticleSystem(const SceneImpl& scene) : scene_(scene) {}

    void ParticleSystem::update(double seconds)
    {
        const float step = static_cast<float>(std::clamp(seconds, 0.0, longestFrame));

        // Emitters whose entity or part is gone go; new ones start.
        for (auto it = emitters_.begin(); it != emitters_.end();) {
            const EntityId entity{it->first};
            it = scene_.exists(entity) && scene_.has<ParticleEmitter>(entity) ? std::next(it) : emitters_.erase(it);
        }
        for (const auto [handle, settings] : scene_.registry().view<const ParticleEmitter>().each()) {
            const uint32_t entity = static_cast<uint32_t>(entt::to_integral(handle));
            auto [it, isNew] = emitters_.try_emplace(entity);
            Emitter& emitter = it->second;
            const bool reseed = isNew || emitter.settings.seed != settings.seed;
            emitter.settings = settings;
            clean(emitter.settings);
            if (reseed) emitter.random = seedOf(emitter.settings.seed, entity);
            if (isNew) emitter.particles.reserve(std::min<uint32_t>(emitter.settings.maxParticles, 1024));

            // Where the entity is, and its axes (a scale on it does not make the cone wider or the speed greater).
            const Mat4 world = scene_.worldMatrixOf(handle);
            emitter.position = world[3].xyz();
            const auto axis = [&](size_t column, const Vec3& fallback) {
                const Vec3 value = world[column].xyz();
                return lengthSquared(value) > 1e-12f ? normalize(value) : fallback;
            };
            emitter.right = axis(0, Vec3::unitX());
            emitter.up = axis(1, Vec3::unitY());
            emitter.forward = axis(2, Vec3::unitZ());
        }

        alive_ = 0;
        for (auto& [entity, emitter] : emitters_) {
            advance(emitter, step);
            emit(emitter, step);
            alive_ += emitter.particles.size();
        }
    }

    void ParticleSystem::advance(Emitter& emitter, float seconds) const
    {
        const ParticleEmitter& settings = emitter.settings;
        const float keep = std::exp(-settings.drag * seconds); // the share of the speed that is left after this time
        std::vector<Particle>& particles = emitter.particles;
        for (size_t i = 0; i < particles.size();) {
            Particle& particle = particles[i];
            particle.age += seconds;
            if (particle.age >= particle.lifetime) {
                particle = particles.back(); // the last takes its place: the order of particles is not kept, and need not be
                particles.pop_back();
                continue;
            }
            particle.velocity = (particle.velocity + settings.acceleration * seconds) * keep;
            particle.position += particle.velocity * seconds;
            ++i;
        }
    }

    void ParticleSystem::emit(Emitter& emitter, float seconds) const
    {
        const ParticleEmitter& settings = emitter.settings;
        // `emitting` going false and true again starts a `duration` again.
        if (!settings.emitting) {
            emitter.wasEmitting = false;
            emitter.finished = false;
            emitter.emittedFor = 0.0;
            emitter.owed = 0.0;
            return;
        }
        if (!emitter.wasEmitting) {
            emitter.wasEmitting = true;
            emitter.emittedFor = 0.0;
            emitter.finished = false;
        }
        if (emitter.finished || settings.rate <= 0.0f) return;

        // A `duration` that runs out in the middle of this frame emits only for the part that is left of it.
        double emittingFor = seconds;
        if (settings.duration > 0.0f) {
            emittingFor = std::min(emittingFor, static_cast<double>(settings.duration) - emitter.emittedFor);
            emitter.emittedFor += emittingFor;
            if (emitter.emittedFor >= static_cast<double>(settings.duration) - 1e-9) emitter.finished = true;
        }
        emitter.owed += static_cast<double>(settings.rate) * emittingFor + 1e-9; // (the 1e-9: a rate that comes to a whole number in decimal comes to it here too)

        const float cosSpread = std::cos(settings.spread * (std::numbers::pi_v<float> / 180.0f));
        std::vector<Particle>& particles = emitter.particles;
        while (emitter.owed >= 1.0) {
            if (particles.size() >= settings.maxParticles) {
                emitter.owed -= std::floor(emitter.owed); // what the cap holds back is dropped, and does not pile up to burst when room is made
                break;
            }
            emitter.owed -= 1.0;
            // A direction at random inside the cone around the entity's up: the angle from the axis (even over the area of the cap of the sphere), and the turn around it.
            const float cosine = 1.0f - unit(emitter.random) * (1.0f - cosSpread);
            const float sine = std::sqrt(std::max(0.0f, 1.0f - cosine * cosine));
            const float turn = unit(emitter.random) * 2.0f * std::numbers::pi_v<float>;
            const Vec3 direction = emitter.right * (sine * std::cos(turn)) + emitter.up * cosine + emitter.forward * (sine * std::sin(turn));
            const float speed = between(emitter.random, settings.speedMin, settings.speedMax);

            Particle particle;
            particle.velocity = direction * speed;
            particle.lifetime = between(emitter.random, settings.lifetimeMin, settings.lifetimeMax);
            // It was made at some moment in the frame: it has been moving since (so a long frame is a line of dots, not a clump).
            particle.age = unit(emitter.random) * static_cast<float>(emittingFor);
            particle.position = emitter.position + particle.velocity * particle.age;
            if (particle.age >= particle.lifetime) continue; // a lifetime shorter than the part of the frame it was made in: it is already over
            particles.push_back(particle);
        }
    }

    void ParticleSystem::collect(const Vec3& cameraPosition, std::vector<ParticleInstance>& instances, std::vector<Batch>& batches) const
    {
        instances.clear();
        batches.clear();
        for (const auto& [entity, emitter] : emitters_) {
            if (emitter.particles.empty()) continue;
            const ParticleEmitter& settings = emitter.settings;
            const auto first = static_cast<uint32_t>(instances.size());
            for (const Particle& particle : emitter.particles) {
                const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
                const float size = settings.sizeStart + (settings.sizeEnd - settings.sizeStart) * t;
                const Color color = mix(settings.colorStart, settings.colorEnd, t);
                instances.push_back({Vec4{particle.position, size}, Vec4{color.r, color.g, color.b, color.a}});
            }
            if (settings.blend == ParticleBlend::Alpha) {
                std::sort(instances.begin() + first, instances.end(), [&](const ParticleInstance& a, const ParticleInstance& b) {
                    return lengthSquared(a.positionSize.xyz() - cameraPosition) > lengthSquared(b.positionSize.xyz() - cameraPosition);
                });
            }
            batches.push_back({settings.blend, first, static_cast<uint32_t>(instances.size()) - first});
        }
    }

} // Lens::Internal
