#include "Weather.hpp"

#include "Lightning.hpp"
#include "Scatter.hpp"
#include "StressRamp.hpp"

namespace Bench {

    struct WeatherState {
        std::vector<Lens::EntityId> rain;
        std::vector<Lens::EntityId> mist;
        Lens::EntityId lightning;
        unsigned seed{1};
    };

    Weather::Density Weather::densityFor(Preset preset)
    {
        switch (preset) {
            case Preset::Low: return {2, 2000, 1};
            case Preset::Medium: return {4, 5000, 2};
            case Preset::High: return {6, 15000, 4};
            case Preset::Ultra: return {8, 25000, 6}; // 200,000 alive: the particles are worked out on the CPU, 480,000 cost 34 ms a frame (finding 24)
        }
        return {2, 2000, 1};
    }

    Weather::Density Weather::scaled(const Density& density, float scale)
    {
        const size_t total = scaledCount(static_cast<size_t>(density.rainEmitters) * static_cast<size_t>(density.particlesEach), scale);
        const size_t cap = Lens::maxParticlesPerEmitter;
        Density result = density;
        const size_t emitters = std::max<size_t>((total + cap - 1) / cap, static_cast<size_t>(density.rainEmitters));
        result.rainEmitters = static_cast<int>(emitters);
        result.particlesEach = static_cast<int>(std::min(cap, total / emitters));
        return result;
    }

    size_t Weather::rainEmitters() const
    {
        return state_ ? state_->rain.size() : 0;
    }

    std::shared_ptr<Weather> Weather::plan(SceneContext& context, BuildPlan& plan, const Density& density)
    {
        auto result = std::make_shared<Weather>();
        result->state_ = std::make_shared<WeatherState>();
        SceneContext* c = &context;
        const std::shared_ptr<WeatherState> state = result->state_;
        state->seed = context.options().seed;
        plan.add("Rain", [c, state, density] {
            Lens::Scene& scene = c->engine().scene();
            const int n = std::max(density.rainEmitters, 1);
            for (int i = 0; i < n; ++i) {
                Lens::ParticleEmitter rain;
                rain.maxParticles = static_cast<uint32_t>(std::min(density.particlesEach, static_cast<int>(Lens::maxParticlesPerEmitter)));
                rain.lifetimeMin = 1.8f;
                rain.lifetimeMax = 2.4f;
                rain.rate = static_cast<float>(rain.maxParticles) / 2.1f;
                rain.speedMin = 20.0f;
                rain.speedMax = 26.0f;
                rain.spread = 55.0f;
                rain.acceleration = {-1.5f, -4.0f, 0.0f}; // the wind
                rain.drag = 0.0f;
                rain.sizeStart = 0.05f;
                rain.sizeEnd = 0.05f;
                rain.colorStart = {0.75f, 0.82f, 0.95f, 0.30f};
                rain.colorEnd = {0.75f, 0.82f, 0.95f, 0.20f};
                rain.blend = Lens::ParticleBlend::Alpha;
                rain.seed = static_cast<uint32_t>(i) + 11u;
                const Lens::EntityId id = scene.create("Rain").setParticleEmitter(rain);
                // The emitter's up is where it sprays: turned over, down.
                scene.transform(id).rotation = Lens::Quat::fromEuler(Lens::Angle::degrees(180.0f), Lens::Angle::degrees(0.0f), Lens::Angle::degrees(0.0f));
                scene.transform(id).position = {-120.0f + 240.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n), 46.0f, -22.0f};
                state->rain.push_back(c->keep(id));
            }
        }, 2.0);
        plan.add("Mist and lightning", [c, state, density] {
            Lens::Scene& scene = c->engine().scene();
            const int n = std::max(density.mistEmitters, 1);
            for (int i = 0; i < n; ++i) {
                Lens::ParticleEmitter mist;
                mist.maxParticles = 3000;
                mist.rate = 300.0f;
                mist.lifetimeMin = 6.0f;
                mist.lifetimeMax = 10.0f;
                mist.speedMin = 0.5f;
                mist.speedMax = 2.0f;
                mist.spread = 80.0f;
                mist.acceleration = {1.0f, 0.05f, 0.0f};
                mist.drag = 0.3f;
                mist.sizeStart = 3.0f;
                mist.sizeEnd = 7.0f;
                mist.colorStart = {0.4f, 0.45f, 0.55f, 0.0f};
                mist.colorEnd = {0.4f, 0.45f, 0.55f, 0.0f};
                mist.colorStart.a = 0.025f;
                mist.blend = Lens::ParticleBlend::Alpha;
                mist.seed = static_cast<uint32_t>(i) + 101u;
                const Lens::EntityId id = scene.create("Mist").setParticleEmitter(mist);
                scene.transform(id).position = {-110.0f + 220.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n), 2.5f, -26.0f};
                state->mist.push_back(c->keep(id));
            }
            // The lightning: a second sun, dark between the strikes.
            state->lightning = c->keep(scene.create("Lightning").setLight({.direction = {0.35f, -0.8f, -0.45f}, .color = {0.75f, 0.82f, 1.0f}, .intensity = 0.0f}));
        }, 1.0);
        return result;
    }

    void Weather::update(SceneContext& context, double time)
    {
        if (!state_) return;
        Lens::Scene& scene = context.engine().scene();
        if (!scene.exists(state_->lightning)) return;
        Lens::DirectionalLight light = scene.light(state_->lightning);
        light.intensity = 9.0f * lightningFlash(time, state_->seed);
        scene.setLight(state_->lightning, light);
    }

} // Bench
