#include "Avalanche.hpp"

#include <algorithm>
#include <cmath>
#include "Docks.hpp"
#include "Kit.hpp"
#include "Scatter.hpp"
#include "StackPlan.hpp"
#include "StressRamp.hpp"

namespace Bench {

    namespace {

        using Lens::Vec3;

        constexpr float collapseAt = 1.5f;     // seconds into the scene
        constexpr int workerCount = 12;
        constexpr int raysPerFrame = 8;
        constexpr int overlapsPerFrame = 4;

    } // namespace

    struct CargoState {
        YardPlan plan;
        YardRegion region;
        std::vector<Lens::EntityId> crates;       // in the order of the plan
        std::vector<Lens::EntityId> blocks;       // the dust emitters, one at the foot of each block
        std::vector<Lens::EntityId> workers;
        float ground{0.0f};
        bool collapsed{false};
        size_t bodies{0};
    };

    std::shared_ptr<CargoYard> CargoYard::plan(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& docks, size_t target, const YardRegion& region)
    {
        auto result = std::make_shared<CargoYard>();
        result->state_ = std::make_shared<CargoState>();
        result->state_->region = region;
        SceneContext* c = &context;
        const std::shared_ptr<CargoState> yard = result->state_;
        plan.add("The cargo", [yard, docks, target] {
            yard->ground = docks->quayHeight;
            StackSpec spec;
            yard->plan = planYard(target, yard->region.x0, yard->region.z0, yard->region.x1, yard->region.z1, yard->ground, spec);
        }, 1.0);

        // The crates are made in batches, so that the loading bar moves.
        constexpr size_t batch = 4000;
        const size_t batches = (target + batch - 1) / batch;
        for (size_t b = 0; b < batches; ++b) {
            plan.add("Crates", [c, yard, b] {
                Lens::Assets& assets = c->engine().assets();
                Lens::Scene& scene = c->engine().scene();
                static const char* const looks[] = {"weathered_planks", "rusty_painted_metal", "corrugated_iron", "worn_planks"};
                static const Lens::Color tints[] = {{0.9f, 0.8f, 0.65f, 1.0f}, {0.8f, 0.4f, 0.3f, 1.0f}, {0.4f, 0.55f, 0.65f, 1.0f}, {0.75f, 0.7f, 0.5f, 1.0f}};
                const Lens::MeshHandle cube = assets.cube();
                const size_t from = b * batch;
                const size_t to = std::min(yard->plan.crates.size(), from + batch);
                for (size_t i = from; i < to; ++i) {
                    const Crate& crate = yard->plan.crates[i];
                    const size_t look = static_cast<size_t>(crate.block) % 4;
                    const Lens::MaterialHandle material = pbrMaterial(*c, looks[look], tints[look], 0.8f, tints[look]);
                    Lens::Collider box; // the unit cube: the entity's scale gives the size
                    Lens::RigidBody body;
                    body.mass = 60.0f;
                    body.friction = 0.7f;
                    body.restitution = 0.05f;
                    body.linearDamping = 0.02f;
                    body.angularDamping = 0.05f;
                    const Lens::EntityId id = scene.create("Crate").setMesh(cube, material).setCollider(box).setRigidBody(body);
                    scene.transform(id).position = crate.centre;
                    scene.transform(id).scale = {1.4f, 1.4f, 1.4f};
                    yard->crates.push_back(c->keep(id));
                    ++yard->bodies;
                }
            }, 4.0);
        }

        plan.add("Ground and workers", [c, yard, docks] {
            Lens::Scene& scene = c->engine().scene();
            // The yard's floor and the quay wall, solid: the crates need something to stand on.
            Lens::Collider floor;
            floor.size = {160.0f, 1.0f, 140.0f};
            const Lens::EntityId ground = scene.create("Yard floor").setCollider(floor).setRigidBody({.type = Lens::BodyType::Static});
            scene.transform(ground).position = {0.0f, yard->ground - 1.0f, -80.0f};
            c->keep(ground);
            // Workers: capsules that run along the road, moved by the physics' own `move`, with no body (they are kinematic by the engine's rule: they shove what they meet).
            for (int i = 0; i < workerCount; ++i) {
                Lens::Collider capsule;
                capsule.shape = Lens::ColliderShape::Capsule;
                capsule.size = {0.35f, 0.55f, 0.0f};
                const Vec3 start{-100.0f + 17.0f * static_cast<float>(i), docks->quayHeight + 1.0f, -25.0f + (i % 2 == 0 ? -2.0f : 2.0f)};
                const Lens::EntityId worker = scene.create("Worker").setMesh(c->engine().assets().cube(), c->makeMaterial(Lens::MaterialDesc{.baseColor = {0.9f, 0.55f, 0.1f, 1.0f}})).setCollider(capsule);
                scene.transform(worker).position = start;
                scene.transform(worker).scale = {0.6f, 1.8f, 0.6f};
                yard->workers.push_back(c->keep(worker));
            }
        }, 1.0);

        // Floodlights on the poles of the yard, so that the cargo is seen at night: a row of tall lamps along the aisle in front of the stacks.
        plan.add("Floodlights", [c, yard] {
            Lens::Scene& scene = c->engine().scene();
            const float span = yard->region.x1 - yard->region.x0;
            for (int i = 0; i < 8; ++i) {
                const Lens::EntityId lamp = scene.create("Floodlight").setPointLight({.color = {1.0f, 0.93f, 0.8f}, .intensity = 90.0f, .radius = 55.0f});
                scene.transform(lamp).position = {yard->region.x0 + span * (static_cast<float>(i) + 0.5f) / 8.0f, yard->ground + 16.0f, yard->region.z0 + 6.0f};
                c->keep(lamp);
            }
        }, 1.0);

        plan.add("Dust", [c, yard] {
            Lens::Scene& scene = c->engine().scene();
            for (const Crate& crate : yard->plan.crates) {
                if (crate.layer != 0 || crate.column != 0 || crate.row != 0) continue;
                Lens::ParticleEmitter dust;
                dust.emitting = false;
                dust.rate = 3000.0f;
                dust.duration = 4.0f;
                dust.maxParticles = 6000;
                dust.lifetimeMin = 2.0f;
                dust.lifetimeMax = 5.0f;
                dust.speedMin = 2.0f;
                dust.speedMax = 9.0f;
                dust.spread = 80.0f;
                dust.acceleration = {0.0f, 0.4f, 0.0f};
                dust.drag = 0.8f;
                dust.sizeStart = 1.5f;
                dust.sizeEnd = 6.0f;
                dust.colorStart = {0.5f, 0.47f, 0.42f, 0.35f};
                dust.colorEnd = {0.4f, 0.38f, 0.35f, 0.0f};
                dust.blend = Lens::ParticleBlend::Alpha;
                dust.seed = static_cast<uint32_t>(crate.block) + 1u;
                const Lens::EntityId id = scene.create("Dust").setParticleEmitter(dust);
                scene.transform(id).position = {crate.centre.x + 8.0f, yard->ground + 0.5f, crate.centre.z + 6.0f};
                yard->blocks.push_back(c->keep(id));
            }
        }, 1.0);
        return result;
    }

    size_t CargoYard::bodies() const
    {
        return state_ ? state_->bodies : 0;
    }

    void CargoYard::update(SceneContext& context, double time)
    {
        if (!state_) return;
        Lens::Engine& engine = context.engine();
        Lens::Physics& physics = engine.physics();
        Lens::Scene& scene = engine.scene();
        CargoState& yard = *state_;
        if (!yard.collapsed && time >= static_cast<double>(collapseAt) && !yard.crates.empty()) collapse(context);

        // The workers run up and down the road, and are stopped by what is there.
        for (size_t i = 0; i < yard.workers.size(); ++i) {
            if (!scene.exists(yard.workers[i])) continue;
            const float direction = i % 2 == 0 ? 1.0f : -1.0f;
            const float dx = direction * 4.0f * static_cast<float>(frameSeconds);
            Lens::MoveResult result;
            physics.move(yard.workers[i], {dx, -0.02f, 0.0f}, &result);
            Vec3& p = scene.transform(yard.workers[i]).position;
            if (std::abs(p.x) > yard.region.x1 - 5.0f) p.x = -p.x * 0.98f;
        }

        // Questions asked of the world every frame: rays down onto the stacks, and what is around some points.
        std::mt19937& random = context.random();
        for (int i = 0; i < raysPerFrame; ++i) {
            const Vec3 origin{randomBetween(random, yard.region.x0, yard.region.x1), 30.0f, randomBetween(random, yard.region.z1, yard.region.z0)};
            Lens::RayHit hit;
            if (physics.raycast({origin, {0.0f, -1.0f, 0.0f}}, 60.0f, ~0u, &hit)) ++answers_;
        }
        Lens::EntityId found[64];
        for (int i = 0; i < overlapsPerFrame; ++i) {
            const Vec3 centre{randomBetween(random, yard.region.x0, yard.region.x1), randomBetween(random, 2.0f, 8.0f), randomBetween(random, yard.region.z1, yard.region.z0)};
            answers_ += physics.overlapSphere(centre, 3.0f, ~0u, found, 64);
        }
    }

    void CargoYard::collapse(SceneContext& context)
    {
        CargoState& yard = *state_;
        yard.collapsed = true;
        Lens::Scene& scene = context.engine().scene();
        Lens::Physics& physics = context.engine().physics();
        for (size_t i = 0; i < yard.plan.crates.size() && i < yard.crates.size(); ++i) {
            const Crate& crate = yard.plan.crates[i];
            if (crate.layer == 0 && crate.block % 2 == 0 && crate.row < 3 && scene.exists(yard.crates[i])) scene.destroy(yard.crates[i]);
        }
        std::mt19937& random = context.random();
        Lens::Collider block;
        Lens::RigidBody body;
        body.mass = 4000.0f;
        body.friction = 0.6f;
        body.continuous = true;
        for (int i = 0; i < 16; ++i) {
            const Lens::EntityId id = scene.create("Wrecking block").setMesh(context.engine().assets().cube(), pbrMaterial(context, "concrete_wall_004", {0.8f, 0.8f, 0.8f, 1.0f}, 0.9f, {0.4f, 0.4f, 0.4f, 1.0f})).setCollider(block).setRigidBody(body);
            scene.transform(id).position = {yard.region.x0 + 15.0f + 13.0f * static_cast<float>(i), yard.ground + 4.0f, yard.region.z0 + 8.0f};
            scene.transform(id).scale = {3.0f, 3.0f, 3.0f};
            context.keep(id);
            physics.setVelocity(id, {randomBetween(random, -4.0f, 4.0f), 6.0f, -38.0f});
        }
        for (const Lens::EntityId emitter : yard.blocks) {
            if (!scene.exists(emitter)) continue;
            Lens::ParticleEmitter dust = scene.particleEmitter(emitter);
            dust.emitting = true;
            scene.setParticleEmitter(emitter, dust);
        }
    }

    namespace {

        // The physics scene: the docks with a bare yard, and the cargo yard.
        class AvalancheScene final : public BenchScene {
        public:
            [[nodiscard]] const char* name() const override { return "avalanche"; }
            [[nodiscard]] const char* metric() const override { return "physics ms"; }
            [[nodiscard]] TimeBase timeBase() const override { return TimeBase::RealTime; }
            [[nodiscard]] double seconds() const override { return 20.0; }
            [[nodiscard]] bool scalable() const override { return true; }
            [[nodiscard]] double measure(double averageFrameMs, double averagePhysicsStepMs) const override
            {
                static_cast<void>(averageFrameMs);
                return averagePhysicsStepMs;
            }

            void build(SceneContext& context, BuildPlan& plan) override
            {
                docks_ = planDocks(context, plan, bareYardParts());
                yard_ = CargoYard::plan(context, plan, docks_, scaledCount(cargoBudget(context.options().preset), context.options().loadScale));
            context.setCameraPath(CameraPath({{0.0f, {-90.0f, 7.0f, -30.0f}, {-10.0f, 8.0f, -95.0f}, 58.0f},
                                              {6.0f, {-30.0f, 9.0f, -32.0f}, {20.0f, 10.0f, -95.0f}, 58.0f},
                                              {12.0f, {40.0f, 12.0f, -30.0f}, {0.0f, 6.0f, -100.0f}, 60.0f},
                                              {20.0f, {90.0f, 18.0f, -20.0f}, {0.0f, 4.0f, -100.0f}, 60.0f}}));
            }

            void update(SceneContext& context, double time) override
            {
                if (docks_) updateDocks(*docks_, context, time);
                if (yard_) yard_->update(context, time);
            }

        private:
            std::shared_ptr<DocksLayout> docks_;
            std::shared_ptr<CargoYard> yard_;
        };

    } // namespace

    std::unique_ptr<BenchScene> makeAvalancheScene()
    {
        return std::make_unique<AvalancheScene>();
    }

} // Bench
