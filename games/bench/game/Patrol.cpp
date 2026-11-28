#include "Patrol.hpp"

#include <algorithm>
#include <cmath>
#include "Docks.hpp"
#include "Kit.hpp"
#include "Routes.hpp"
#include "Scatter.hpp"
#include "StackPlan.hpp"
#include "StressRamp.hpp"

namespace Bench {

    namespace {

        using Lens::Vec3;

        constexpr float guardSpeed = 2.2f; // metres a second
        constexpr float droneSpeed = 7.0f;
        constexpr float sightRange = 25.0f;
        constexpr size_t torches = 24;

        struct Walker {
            Lens::EntityId entity;
            Route route;
            float offset{0.0f}; // how far along the loop it starts
            float speed{0.0f};
            bool drone{false};
        };

    } // namespace

    struct PatrolState {
        std::vector<Walker> walkers;
        float ground{0.0f};
    };

    std::shared_ptr<Patrol> Patrol::plan(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& docks, size_t blocks, size_t guards, size_t drones, const YardRegion& region)
    {
        auto result = std::make_shared<Patrol>();
        result->state_ = std::make_shared<PatrolState>();
        SceneContext* c = &context;
        const std::shared_ptr<PatrolState> patrol = result->state_;
        plan.add("Cargo yard", [c, patrol, docks, blocks, region] {
            // Blocks of cargo in the yard: one solid, drawn box each (the blocks do not fall in this scene: they are what the guards walk between).
            patrol->ground = docks->quayHeight;
            Lens::Scene& scene = c->engine().scene();
            const StackSpec spec;
            const YardPlan yard = planYard(blocks, region.x0, region.z0, region.x1, region.z1, patrol->ground, spec);
            const Lens::MaterialHandle material = pbrMaterial(*c, "rusty_painted_metal", {0.3f, 0.34f, 0.42f, 1.0f}, 0.8f, {0.4f, 0.3f, 0.25f, 1.0f});
            const float width = static_cast<float>(spec.columns) * spec.size;
            const float depth = static_cast<float>(spec.rows) * spec.size;
            const float height = static_cast<float>(spec.layers) * spec.size;
            std::vector<bool> seen(yard.blocks, false);
            for (const Crate& crate : yard.crates) {
                const size_t block = static_cast<size_t>(crate.block);
                if (seen[block]) continue;
                seen[block] = true;
                // the first crate met of a block is at its low corner: the block's middle follows from it
                const Vec3 middle{crate.centre.x + width * 0.5f - spec.size * 0.5f, patrol->ground + height * 0.5f, crate.centre.z + depth * 0.5f - spec.size * 0.5f};
                Lens::Collider box;
                const Lens::EntityId id = scene.create("Cargo block").setMesh(c->engine().assets().cube(), material).setCollider(box);
                scene.transform(id).position = middle;
                scene.transform(id).scale = {width, height, depth};
                c->keep(id);
            }
            // The containers at the quay: a collider on each stack.
            for (const Vec3& base : docks->containers) {
                Lens::Collider box;
                box.size = {3.05f, 1.3f, 1.22f};
                box.offset = {0.0f, 1.3f, 0.0f};
                const Lens::EntityId id = scene.create("Container collider").setCollider(box);
                scene.transform(id).position = base;
                c->keep(id);
            }
            Lens::Collider floor;
            floor.size = {160.0f, 1.0f, 140.0f};
            const Lens::EntityId slab = scene.create("Yard floor").setCollider(floor);
            scene.transform(slab).position = {0.0f, patrol->ground - 1.0f, -80.0f};
            c->keep(slab);
        }, 2.0);

                        plan.add("Guards and drones", [c, patrol, guards, drones, region] {
            Lens::Scene& scene = c->engine().scene();
            std::mt19937& random = c->random();
            const PatrolArea area{region.x0 + 5.0f, region.z1, region.x1 - 5.0f, region.z0 + 30.0f, patrol->ground + 1.0f};
            const Lens::MeshHandle cube = c->engine().assets().cube();
            const Lens::MaterialHandle suit = c->makeMaterial(Lens::MaterialDesc{.baseColor = {0.15f, 0.2f, 0.3f, 1.0f}});
            const Lens::MaterialHandle glow = c->makeMaterial(Lens::MaterialDesc{.baseColor = {0.9f, 0.1f, 0.1f, 1.0f}, .emissive = {4.0f, 0.2f, 0.1f}});
            for (size_t i = 0; i < guards + drones; ++i) {
                const bool drone = i >= guards;
                Walker w;
                w.drone = drone;
                w.route = makeRoute(area, 5 + static_cast<int>(random() % 4), randomBetween(random, 8.0f, 35.0f), random);
                for (Vec3& p : w.route.points) p.y = patrol->ground + (drone ? 6.0f : 1.0f);
                w.offset = randomBetween(random, 0.0f, w.route.length);
                w.speed = drone ? droneSpeed : guardSpeed;
                Lens::Collider body;
                if (drone) {
                    body.shape = Lens::ColliderShape::Sphere;
                    body.size = {0.4f, 0.0f, 0.0f};
                } else {
                    body.shape = Lens::ColliderShape::Capsule;
                    body.size = {0.35f, 0.55f, 0.0f};
                }
                Lens::EntityRef e = scene.create(drone ? "Drone" : "Guard");
                e.setMesh(cube, drone ? glow : suit).setCollider(body);
                const Lens::EntityId id = e;
                scene.transform(id).position = alongRoute(w.route, w.offset).position;
                scene.transform(id).scale = drone ? Vec3{0.8f, 0.3f, 0.8f} : Vec3{0.6f, 1.8f, 0.6f};
                if (!drone && i < torches) {
                    const Lens::EntityId lamp = scene.create("Torch").setSpotLight({.color = {1.0f, 0.95f, 0.8f}, .intensity = 30.0f, .radius = 25.0f, .innerAngle = 12.0f, .outerAngle = 28.0f});
                    scene.transform(lamp).position = {0.0f, 0.6f, 0.0f};
                    scene.setParent(lamp, id);
                    c->keep(lamp);
                }
                w.entity = c->keep(id);
                patrol->walkers.push_back(std::move(w));
            }
        }, 2.0);
        return result;
    }

    void Patrol::update(SceneContext& context, double time)
    {
        if (!state_) return;
        Lens::Physics& physics = context.engine().physics();
        Lens::Scene& scene = context.engine().scene();
        for (const Walker& w : state_->walkers) {
            if (!scene.exists(w.entity)) continue;
            const OnRoute target = alongRoute(w.route, w.offset + w.speed * static_cast<float>(time));
            Vec3& position = scene.transform(w.entity).position;
            const Vec3 motion = target.position - position;
            Lens::MoveResult result;
            physics.move(w.entity, motion, &result);
            if (w.drone) {
                // a sphere swept down to what is under the drone
                Lens::RayHit hit;
                if (physics.sphereCast(position, 0.5f, {0.0f, -1.0f, 0.0f}, 30.0f, ~0u, &hit)) ++answers_;
            } else {
                // a look ahead, and who is near
                Lens::RayHit hit;
                if (physics.raycast({position + Vec3{0.0f, 0.5f, 0.0f}, target.direction}, sightRange, ~0u, &hit)) ++answers_;
                Lens::EntityId near[8];
                answers_ += physics.overlapSphere(position, 4.0f, ~0u, near, 8);
            }
        }
    }

    namespace {

        // The CPU scene: the docks with a bare yard, and the patrol.
        class PatrolScene final : public BenchScene {
        public:
            [[nodiscard]] const char* name() const override { return "patrol"; }
            [[nodiscard]] double seconds() const override { return 20.0; }
            [[nodiscard]] bool scalable() const override { return true; }

            void build(SceneContext& context, BuildPlan& plan) override
            {
                docks_ = planDocks(context, plan, bareYardParts());
                const Preset preset = context.options().preset;
                const float load = context.options().loadScale;
                patrol_ = Patrol::plan(context, plan, docks_, cargoBudget(preset) / 2, scaledCount(guardCount(preset), load), scaledCount(droneCount(preset), load));
                context.setCameraPath(CameraPath({{0.0f, {-100.0f, 18.0f, -24.0f}, {-20.0f, 4.0f, -95.0f}, 58.0f},
                                                  {7.0f, {-40.0f, 22.0f, -24.0f}, {20.0f, 3.0f, -100.0f}, 58.0f},
                                                  {14.0f, {40.0f, 20.0f, -24.0f}, {-10.0f, 3.0f, -100.0f}, 60.0f},
                                                  {20.0f, {100.0f, 20.0f, -24.0f}, {0.0f, 3.0f, -95.0f}, 60.0f}}));
            }

            void update(SceneContext& context, double time) override
            {
                if (docks_) updateDocks(*docks_, context, time);
                if (patrol_) patrol_->update(context, time);
            }

        private:
            std::shared_ptr<DocksLayout> docks_;
            std::shared_ptr<Patrol> patrol_;
        };

    } // namespace

    std::unique_ptr<BenchScene> makePatrolScene()
    {
        return std::make_unique<PatrolScene>();
    }

} // Bench
