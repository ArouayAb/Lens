#include "engine/runtime/EngineInspection.hpp"

#include <algorithm>
#include <vector>
#include "inspect/session/Hash.hpp"

namespace Lens::Internal {

    namespace {

        std::vector<EntityId> entitiesInOrder(const Scene& scene)
        {
            std::vector<EntityId> all;
            all.reserve(scene.entityCount());
            scene.forEach([&all](EntityId entity) { all.push_back(entity); });
            std::sort(all.begin(), all.end(), [](EntityId a, EntityId b) { return a.id < b.id; });
            return all;
        }

        void hashWorld(Inspect::Hasher& hash, const Scene& scene, const std::vector<EntityId>& entities)
        {
            hash.text("world");
            hash.u64(entities.size());
            for (const EntityId entity : entities) {
                const Transform& transform = scene.transform(entity);
                hash.u64(entity.id);
                hash.text(scene.name(entity));
                hash.u64(scene.parent(entity).id);
                hash.f32(transform.position.x);
                hash.f32(transform.position.y);
                hash.f32(transform.position.z);
                hash.f32(transform.rotation.w);
                hash.f32(transform.rotation.x);
                hash.f32(transform.rotation.y);
                hash.f32(transform.rotation.z);
                hash.f32(transform.scale.x);
                hash.f32(transform.scale.y);
                hash.f32(transform.scale.z);
            }
        }

        void hashPhysics(Inspect::Hasher& hash, const RigidBodyWorld& bodies, const std::vector<EntityId>& entities)
        {
            hash.text("physics");
            hash.u64(bodies.bodyCount());
            hash.u64(bodies.awakeBodyCount());
            for (const EntityId entity : entities) {
                if (!bodies.hasBody(entity)) continue;
                const Vec3 velocity = bodies.velocity(entity);
                hash.u64(entity.id);
                hash.f32(velocity.x);
                hash.f32(velocity.y);
                hash.f32(velocity.z);
            }
        }

    } // namespace

    uint64_t EngineSessionHost::hash(Inspect::HashScope scope) const
    {
        const std::vector<EntityId> entities = entitiesInOrder(scene_);
        Inspect::Hasher hash;
        if (scope == Inspect::HashScope::World || scope == Inspect::HashScope::All) hashWorld(hash, scene_, entities);
        if (scope == Inspect::HashScope::Physics || scope == Inspect::HashScope::All) hashPhysics(hash, bodies_, entities);
        return hash.value();
    }

} // Lens::Internal
