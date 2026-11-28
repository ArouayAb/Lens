// Tests of the public API: particle emitters. The part, the scene file, and (see the tests of the pictures below) what is drawn on a real GPU.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("an entity can have a particle emitter: set, read back, changed and removed, and the setter chains")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId torch = scene.create("Torch");
    CHECK_FALSE(scene.hasParticleEmitter(torch));

    ParticleEmitter emitter;
    emitter.rate = 120.0f;
    emitter.maxParticles = 300;
    emitter.spread = 10.0f;
    emitter.acceleration = {0.0f, 2.0f, 0.0f};
    emitter.blend = ParticleBlend::Alpha;
    emitter.seed = 77;
    scene.setParticleEmitter(torch, emitter);
    REQUIRE(scene.hasParticleEmitter(torch));
    CHECK(scene.particleEmitter(torch) == emitter);
    CHECK(scene.component<ParticleEmitter>(torch) != nullptr);

    emitter.rate = 5.0f;
    scene.setParticleEmitter(torch, emitter);
    CHECK(scene.particleEmitter(torch).rate == 5.0f);
    scene.remove<ParticleEmitter>(torch);
    CHECK_FALSE(scene.hasParticleEmitter(torch));

    const EntityRef chained = scene.create("Chained").setParticleEmitter(emitter);
    CHECK(scene.hasParticleEmitter(chained.entity()));
}

TEST_CASE("the defaults of an emitter make something visible: a stream upward that ends in nothing")
{
    const ParticleEmitter emitter;
    CHECK(emitter.emitting);
    CHECK(emitter.rate > 0.0f);
    CHECK(emitter.lifetimeMax >= emitter.lifetimeMin);
    CHECK(emitter.speedMax >= emitter.speedMin);
    CHECK(emitter.colorEnd.a == 0.0f);     // fades out
    CHECK(emitter.blend == ParticleBlend::Additive);
    CHECK(emitter.maxParticles <= maxParticlesPerEmitter);
}

TEST_CASE("a scene file can give an entity an emitter, with every number and choice, and says what is wrong with one that is not right")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_particles.json", R"({ "entities": [ { "name": "Fire", "particleEmitter": {
        "rate": 200, "duration": 2.5, "maxParticles": 500, "lifetime": [0.4, 1.2], "speed": 3, "spread": 15, "acceleration": [0, 3, 0], "drag": 0.5,
        "size": [0.3, 0.05], "colorStart": [4, 2, 0.5], "colorEnd": [1, 0, 0, 0], "blend": "alpha", "seed": 9, "emitting": false } } ] })");
    REQUIRE(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    const EntityId fire = engine->scene().find("Fire");
    REQUIRE(engine->scene().hasParticleEmitter(fire));
    const ParticleEmitter emitter = engine->scene().particleEmitter(fire);
    CHECK(emitter.rate == 200.0f);
    CHECK(emitter.duration == 2.5f);
    CHECK(emitter.maxParticles == 500);
    CHECK(emitter.lifetimeMin == 0.4f);
    CHECK(emitter.lifetimeMax == 1.2f);
    CHECK(emitter.speedMin == 3.0f);
    CHECK(emitter.speedMax == 3.0f);
    CHECK(emitter.acceleration.y == 3.0f);
    CHECK(emitter.sizeStart == 0.3f);
    CHECK(emitter.colorStart.r == 4.0f);   // brighter than 1: a glow
    CHECK(emitter.colorEnd.a == 0.0f);
    CHECK(emitter.blend == ParticleBlend::Alpha);
    CHECK(emitter.seed == 9);
    CHECK_FALSE(emitter.emitting);

    struct Bad {
        const char* what;
        const char* json;
        const char* message;
    };
    const Bad wrong[] = {
        {"not an object", R"("fire")", "must be an object"},
        {"a negative rate", R"({ "rate": -1 })", "rate"},
        {"too many particles", R"({ "maxParticles": 1000000 })", "maxParticles"},
        {"no particles", R"({ "maxParticles": 0 })", "maxParticles"},
        {"a lifetime the wrong way round", R"({ "lifetime": [2, 1] })", "lifetime"},
        {"a lifetime of nothing", R"({ "lifetime": 0 })", "lifetime"},
        {"a speed that is text", R"({ "speed": "fast" })", "speed"},
        {"a negative size", R"({ "size": [-1, 1] })", "size"},
        {"a colour of two numbers", R"({ "colorStart": [1, 1] })", "colorStart"},
        {"a negative colour", R"({ "colorEnd": [1, -1, 1] })", "colorEnd"},
        {"a blend that does not exist", R"({ "blend": "multiply" })", "blend"},
        {"a seed that is not a number", R"({ "seed": "x" })", "seed"},
    };
    for (const Bad& bad : wrong) {
        INFO(bad.what);
        const auto broken = writeScene("lens_api_particles_broken.json", std::string(R"({ "entities": [ { "name": "Bad", "particleEmitter": )") + bad.json + " } ] }");
        CHECK(engine->scene().loadFile(broken.string().c_str()) == -1);
        CHECK(std::string(lastError()).find(bad.message) != std::string::npos);
        std::filesystem::remove(broken);
    }
}
