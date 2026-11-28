// Tests of the weather: how much rain a preset makes, that the rain falls, and that the lightning follows the flash.
#include <doctest/doctest.h>

#include "BenchSupport.hpp"
#include "Lightning.hpp"
#include "Weather.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("the better the preset the more rain, and no emitter holds more than the engine allows")
{
    const Weather::Density low = Weather::densityFor(Preset::Low);
    const Weather::Density ultra = Weather::densityFor(Preset::Ultra);
    CHECK(low.rainEmitters * low.particlesEach < ultra.rainEmitters * ultra.particlesEach);
    CHECK(ultra.particlesEach <= static_cast<int>(Lens::maxParticlesPerEmitter));
    CHECK(ultra.rainEmitters * ultra.particlesEach >= 200000); // the point of the scene
}

TEST_CASE("the weather makes its emitters, the rain sprays down, and the lightning light follows the flash")
{
    Lens::Ptr<Lens::Engine> engine = makeEngine();
    Options options;
    options.preset = Preset::Low;
    SceneContext context(*engine, options);
    BuildPlan plan;
    const auto weather = Weather::plan(context, plan, Weather::densityFor(Preset::Low));
    plan.runAll();
    CHECK(weather->rainEmitters() == 2);

    Lens::EntityId strike, rain;
    engine->scene().forEach([&](Lens::EntityId e) {
        const std::string name = engine->scene().name(e);
        if (name == "Lightning") strike = e;
        if (name == "Rain") rain = e;
    });
    REQUIRE_FALSE(strike.isNull());
    REQUIRE_FALSE(rain.isNull());
    const Lens::Vec3 up = engine->scene().transform(rain).rotation * Lens::Vec3{0.0f, 1.0f, 0.0f};
    CHECK(up.y == doctest::Approx(-1.0f).epsilon(1e-4));

    float brightest = 0.0f;
    for (double t = 0.0; t < 5.0; t += 0.01) {
        weather->update(context, t);
        const float intensity = engine->scene().light(strike).intensity;
        CHECK(intensity == doctest::Approx(9.0f * lightningFlash(t, options.seed)));
        brightest = std::max(brightest, intensity);
    }
    CHECK(brightest > 4.0f);
}

TEST_CASE("scaling the rain scales the particles, and past what an emitter holds it adds emitters")
{
    const Weather::Density base = Weather::densityFor(Preset::Ultra);
    const Weather::Density same = Weather::scaled(base, 1.0f);
    CHECK(same.rainEmitters == base.rainEmitters);
    CHECK(same.particlesEach == base.particlesEach);
    const Weather::Density half = Weather::scaled(base, 0.5f);
    CHECK(half.rainEmitters * half.particlesEach == doctest::Approx(0.5 * base.rainEmitters * base.particlesEach).epsilon(0.01));
    const Weather::Density huge = Weather::scaled(base, 8.0f);
    CHECK(huge.particlesEach <= static_cast<int>(Lens::maxParticlesPerEmitter));
    CHECK(huge.rainEmitters > base.rainEmitters);
    CHECK(huge.rainEmitters * huge.particlesEach >= static_cast<int>(7.9 * base.rainEmitters * base.particlesEach));
}
