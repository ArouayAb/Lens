// Tests of ParticleSystem: emitters that make particles, move them and end them, with a scene of plain entities and no GPU.
#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include "fixtures/NullWorld.hpp"
#include "engine/scene/ParticleSystem.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    struct Fixture {
        World world;
        ParticleSystem particles{world.scene};

        EntityId addEmitter(const ParticleEmitter& emitter, const Vec3& position = {0, 0, 0}, const char* name = "Emitter")
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = position;
            world.scene.setParticleEmitter(entity, emitter);
            return entity;
        }

        // Moves `frames` frames of `seconds` each.
        void run(int frames, double seconds)
        {
            for (int i = 0; i < frames; ++i) particles.update(seconds);
        }

        std::vector<ParticleInstance> collect(const Vec3& camera = {0, 0, 100}, std::vector<ParticleSystem::Batch>* batches = nullptr) const
        {
            std::vector<ParticleInstance> instances;
            std::vector<ParticleSystem::Batch> local;
            particles.collect(camera, instances, batches != nullptr ? *batches : local);
            return instances;
        }
    };

    // A steady stream: made so that the numbers of the tests are easy: a particle lives 10 seconds (long), goes at 1 metre a second.
    ParticleEmitter steady(float rate)
    {
        ParticleEmitter emitter;
        emitter.rate = rate;
        emitter.lifetimeMin = emitter.lifetimeMax = 10.0f;
        emitter.speedMin = emitter.speedMax = 1.0f;
        emitter.spread = 0.0f;
        emitter.maxParticles = 100000;
        return emitter;
    }

} // namespace

TEST_CASE("a scene without emitters has no particles, and an emitter makes as many as its rate says for the time that passed")
{
    Fixture f;
    f.particles.update(1.0);
    CHECK(f.particles.aliveCount() == 0);
    CHECK(f.particles.emitterCount() == 0);

    f.addEmitter(steady(100.0f));
    f.particles.update(0.1); // the first frame of an emitter makes its share of that frame
    CHECK(f.particles.emitterCount() == 1);
    CHECK(f.particles.aliveCount() == 10);
    f.run(9, 0.1);
    CHECK(f.particles.aliveCount() == 100);
}

TEST_CASE("a share of a particle that is owed carries over to the next frame, so a slow rate makes the right number over time")
{
    Fixture f;
    f.addEmitter(steady(10.0f));
    f.run(20, 0.05); // 10 a second, 20 frames of a twentieth: one particle every other frame
    CHECK(f.particles.aliveCount() == 10);
    f.run(20, 0.05);
    CHECK(f.particles.aliveCount() == 20);

    Fixture g;
    g.addEmitter(steady(1.0f));
    g.run(7, 0.1); // 0.7 particles: none yet
    CHECK(g.particles.aliveCount() == 0);
    g.run(3, 0.1); // 1.0
    CHECK(g.particles.aliveCount() == 1);
}

TEST_CASE("particles end when their life does, and the count goes back to nothing when the emitter has stopped")
{
    Fixture f;
    ParticleEmitter emitter = steady(100.0f);
    emitter.lifetimeMin = emitter.lifetimeMax = 0.5f;
    const EntityId entity = f.addEmitter(emitter);
    f.run(10, 0.1);
    CHECK(f.particles.aliveCount() > 30);
    CHECK(f.particles.aliveCount() <= 51); // about half a second of them

    emitter.emitting = false;
    f.world.scene.setParticleEmitter(entity, emitter);
    f.run(7, 0.1);
    CHECK(f.particles.aliveCount() == 0);
    CHECK(f.particles.emitterCount() == 1); // the emitter is there, with nothing in it
}

TEST_CASE("an emitter is never over its maximum, and what the maximum holds back does not come out all at once when there is room")
{
    Fixture f;
    ParticleEmitter emitter = steady(1000.0f);
    emitter.maxParticles = 50;
    emitter.lifetimeMin = emitter.lifetimeMax = 0.3f;
    f.addEmitter(emitter);
    for (int i = 0; i < 40; ++i) {
        f.particles.update(0.05);
        CHECK(f.particles.aliveCount() <= 50);
    }
    CHECK(f.particles.aliveCount() == 50);
}

TEST_CASE("a duration is a burst: it emits for that long and stops, and emitting going false and true starts it again")
{
    Fixture f;
    ParticleEmitter emitter = steady(100.0f);
    emitter.duration = 0.5f;
    const EntityId entity = f.addEmitter(emitter);
    f.run(20, 0.1); // two seconds
    CHECK(f.particles.aliveCount() == 50); // half a second at 100 a second
    f.run(20, 0.1);
    CHECK(f.particles.aliveCount() == 50); // nothing more

    emitter.emitting = false;
    f.world.scene.setParticleEmitter(entity, emitter);
    f.particles.update(0.1);
    emitter.emitting = true;
    f.world.scene.setParticleEmitter(entity, emitter);
    f.run(20, 0.1);
    CHECK(f.particles.aliveCount() == 100); // another burst
}

TEST_CASE("the same seed makes the same particles, another seed other ones, and two emitters with the same seed are not copies of each other")
{
    ParticleEmitter emitter = steady(200.0f);
    emitter.spread = 40.0f;
    emitter.speedMin = 1.0f;
    emitter.speedMax = 5.0f;
    emitter.seed = 5;
    Fixture a, b, c;
    a.addEmitter(emitter);
    b.addEmitter(emitter);
    emitter.seed = 6;
    c.addEmitter(emitter);
    for (Fixture* f : {&a, &b, &c}) f->run(10, 0.05);
    const std::vector<ParticleInstance> first = a.collect();
    const std::vector<ParticleInstance> second = b.collect();
    const std::vector<ParticleInstance> third = c.collect();
    REQUIRE(first.size() == second.size());
    REQUIRE(first.size() > 50);
    bool same = true, other = false;
    for (size_t i = 0; i < first.size(); ++i) {
        same = same && first[i].positionSize.x == second[i].positionSize.x && first[i].positionSize.y == second[i].positionSize.y && first[i].positionSize.z == second[i].positionSize.z;
        other = other || (i < third.size() && first[i].positionSize.x != third[i].positionSize.x);
    }
    CHECK(same);
    CHECK(other);

    Fixture twins;
    ParticleEmitter shared = steady(200.0f);
    shared.spread = 40.0f;
    twins.addEmitter(shared, {0, 0, 0}, "One");
    twins.addEmitter(shared, {0, 0, 0}, "Two");
    twins.run(5, 0.05);
    std::vector<ParticleSystem::Batch> batches;
    const std::vector<ParticleInstance> both = twins.collect({0, 0, 100}, &batches);
    REQUIRE(batches.size() == 2);
    CHECK(both[batches[0].first].positionSize.x != both[batches[1].first].positionSize.x); // not copies
}

TEST_CASE("particles go in a cone around the entity's up, as wide as the spread, and turn with the entity")
{
    ParticleEmitter emitter = steady(2000.0f);
    emitter.spread = 30.0f;
    emitter.lifetimeMin = emitter.lifetimeMax = 100.0f;
    emitter.speedMin = emitter.speedMax = 10.0f;
    Fixture f;
    f.addEmitter(emitter);
    f.particles.update(0.1);
    const std::vector<ParticleInstance> straight = f.collect();
    REQUIRE(straight.size() > 150);
    float widest = 0.0f;
    for (const ParticleInstance& particle : straight) {
        const Vec3 from = particle.positionSize.xyz(); // from the origin: its direction times how far it has gone
        const float angle = std::acos(std::clamp(from.y / length(from), -1.0f, 1.0f)) * (180.0f / std::numbers::pi_v<float>);
        widest = std::max(widest, angle);
        CHECK(angle <= 30.5f);
    }
    CHECK(widest > 25.0f); // the cone is filled, not only its middle

    // Turned a quarter around z, the entity's up is the world's -x (or +x): the particles go sideways.
    Fixture g;
    const EntityId entity = g.addEmitter(emitter);
    g.world.scene.transform(entity).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitZ());
    g.particles.update(0.1);
    const std::vector<ParticleInstance> sideways = g.collect();
    REQUIRE(sideways.size() > 150);
    for (const ParticleInstance& particle : sideways) CHECK(std::fabs(particle.positionSize.x) > std::fabs(particle.positionSize.y));
    // A scale on the entity changes neither the cone nor the speed.
    Fixture h;
    const EntityId big = h.addEmitter(emitter);
    h.world.scene.transform(big).scale = {5, 5, 5};
    h.particles.update(0.1);
    float farthest = 0.0f;
    for (const ParticleInstance& particle : h.collect()) farthest = std::max(farthest, length(particle.positionSize.xyz()));
    CHECK(farthest <= 10.0f * 0.1f + 0.01f);
}

TEST_CASE("the acceleration pulls the particles, the drag slows them, and particles stay where they were made when the emitter moves")
{
    ParticleEmitter fall = steady(0.0f);
    fall.rate = 0.0f;
    // One particle by hand: a burst of one.
    fall.rate = 10.0f;
    fall.duration = 0.1f;
    fall.speedMin = fall.speedMax = 0.0f;
    fall.acceleration = {0.0f, -10.0f, 0.0f};
    fall.lifetimeMin = fall.lifetimeMax = 100.0f;
    Fixture f;
    const EntityId entity = f.addEmitter(fall, {0, 50, 0});
    f.particles.update(0.1); // the one particle is made
    REQUIRE(f.particles.aliveCount() == 1);
    f.run(10, 0.1);          // a second
    const float y = f.collect()[0].positionSize.y;
    CHECK(y < 50.0f - 4.0f); // it fell about half of g t squared: 5 metres
    CHECK(y > 50.0f - 6.5f);

    // The emitter moves away: the particle does not follow it.
    f.world.scene.transform(entity).position = {1000, 0, 0};
    f.particles.update(0.1);
    CHECK(f.collect()[0].positionSize.x < 1.0f);

    ParticleEmitter slow = steady(0.0f);
    slow.rate = 10.0f;
    slow.duration = 0.1f;
    slow.speedMin = slow.speedMax = 10.0f;
    slow.drag = 3.0f;
    Fixture g;
    g.addEmitter(slow);
    g.particles.update(0.1);
    const float before = length(g.collect()[0].positionSize.xyz());
    g.run(10, 0.1);
    const float after = length(g.collect()[0].positionSize.xyz());
    // With drag 3 a second takes the speed to a twentieth: the distance it goes is at most a third of what it would go without.
    CHECK(after - before < 4.0f);
    CHECK(after > before);
}

TEST_CASE("an emitter whose entity is destroyed, or that loses its part, is dropped with its particles")
{
    Fixture f;
    const EntityId first = f.addEmitter(steady(100.0f), {0, 0, 0}, "One");
    const EntityId second = f.addEmitter(steady(100.0f), {0, 0, 0}, "Two");
    f.run(3, 0.1);
    CHECK(f.particles.emitterCount() == 2);
    const size_t both = f.particles.aliveCount();
    f.world.scene.destroy(first);
    f.particles.update(0.0);
    CHECK(f.particles.emitterCount() == 1);
    CHECK(f.particles.aliveCount() < both);
    f.world.scene.remove<ParticleEmitter>(second);
    f.particles.update(0.0);
    CHECK(f.particles.emitterCount() == 0);
    CHECK(f.particles.aliveCount() == 0);
}

TEST_CASE("a long frame counts as a tenth of a second, and a frame of no time makes nothing")
{
    Fixture f;
    f.addEmitter(steady(100.0f));
    f.particles.update(5.0); // a window being dragged
    CHECK(f.particles.aliveCount() == 10);
    f.particles.update(0.0);
    CHECK(f.particles.aliveCount() == 10);
    f.particles.update(-1.0);
    CHECK(f.particles.aliveCount() == 10);
}

TEST_CASE("the collected instances have the size and the colour of their age, one batch for each emitter that has particles, and the alpha ones are sorted far to near")
{
    ParticleEmitter additive = steady(100.0f);
    additive.lifetimeMin = additive.lifetimeMax = 1.0f;
    additive.sizeStart = 1.0f;
    additive.sizeEnd = 0.0f;
    additive.colorStart = {2.0f, 2.0f, 2.0f, 1.0f};
    additive.colorEnd = {0.0f, 0.0f, 0.0f, 0.0f};
    ParticleEmitter smoke = steady(100.0f);
    smoke.blend = ParticleBlend::Alpha;
    smoke.spread = 90.0f;
    smoke.speedMin = 0.5f;
    smoke.speedMax = 4.0f;
    ParticleEmitter idle = steady(0.0f);
    Fixture f;
    f.addEmitter(additive, {0, 0, 0}, "A");
    f.addEmitter(smoke, {0, 0, 0}, "B");
    f.addEmitter(idle, {0, 0, 0}, "C");
    f.run(5, 0.1);
    std::vector<ParticleSystem::Batch> batches;
    const Vec3 camera{0, 0, 50};
    const std::vector<ParticleInstance> instances = f.collect(camera, &batches);
    REQUIRE(batches.size() == 2); // the idle one has nothing to draw
    CHECK(batches[0].blend == ParticleBlend::Additive);
    CHECK(batches[1].blend == ParticleBlend::Alpha);
    CHECK(batches[0].first == 0);
    CHECK(batches[1].first == batches[0].count);
    CHECK(batches[0].count + batches[1].count == instances.size());

    for (uint32_t i = 0; i < batches[0].count; ++i) { // size and colour follow the age: half way is half size and half the light
        const ParticleInstance& p = instances[batches[0].first + i];
        CHECK(p.positionSize.w >= 0.0f);
        CHECK(p.positionSize.w <= 1.0f);
        CHECK(p.color.x == doctest::Approx(p.positionSize.w * 2.0f).epsilon(0.01)); // light 2 * (1 - t) and size 1 - t
        CHECK(p.color.w == doctest::Approx(p.positionSize.w).epsilon(0.01));
    }
    float lastDistance = std::numeric_limits<float>::max();
    for (uint32_t i = 0; i < batches[1].count; ++i) {
        const float distance = length(instances[batches[1].first + i].positionSize.xyz() - camera);
        CHECK(distance <= lastDistance + 1e-4f);
        lastDistance = distance;
    }
}

TEST_CASE("numbers that make no sense are brought to ones that do: nothing is negative, backwards or not a number")
{
    ParticleEmitter emitter;
    emitter.rate = std::numeric_limits<float>::quiet_NaN();
    emitter.lifetimeMin = -3.0f;
    emitter.lifetimeMax = -1.0f;
    emitter.speedMin = 5.0f;
    emitter.speedMax = 1.0f;
    emitter.spread = 500.0f;
    emitter.maxParticles = 0;
    emitter.sizeStart = -1.0f;
    emitter.acceleration = {std::numeric_limits<float>::infinity(), 0.0f, 0.0f};
    Fixture f;
    f.addEmitter(emitter);
    CHECK_NOTHROW(f.run(5, 0.1));
    emitter.rate = 100.0f;
    emitter.maxParticles = 4000000000u;
    f.world.scene.setParticleEmitter(f.world.scene.find("Emitter"), emitter);
    CHECK_NOTHROW(f.run(5, 0.1));
    for (const ParticleInstance& particle : f.collect()) {
        CHECK(std::isfinite(particle.positionSize.x));
        CHECK(std::isfinite(particle.positionSize.y));
        CHECK(particle.positionSize.w >= 0.0f);
    }
    CHECK(f.particles.aliveCount() <= maxParticlesPerEmitter);
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("once their lists have their room, updating and collecting the particles allocates nothing")
{
    Fixture f;
    ParticleEmitter emitter = steady(300.0f);
    emitter.lifetimeMin = emitter.lifetimeMax = 1.0f;
    emitter.spread = 40.0f;
    f.addEmitter(emitter);
    ParticleEmitter smoke = emitter;
    smoke.blend = ParticleBlend::Alpha;
    f.addEmitter(smoke, {1, 0, 0}, "Smoke");
    std::vector<ParticleInstance> instances;
    std::vector<ParticleSystem::Batch> batches;
    f.run(60, 0.05); // the lists grow to what the emitters need (a second of them, many times over)
    f.particles.collect({0, 0, 50}, instances, batches);
    const AllocationTotals before = allocationTotals();
    f.run(20, 0.05);
    f.particles.collect({0, 0, 50}, instances, batches);
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
}
#endif
