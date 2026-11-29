#include "engine/zoom/ZoomSessionAdapter.hpp"

#include <algorithm>
#include <vector>
#include "zoom/server/session/Hash.hpp"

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

        void hashWorld(Zoom::Hasher& hash, const Scene& scene, const std::vector<EntityId>& entities)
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

        void hashPhysics(Zoom::Hasher& hash, const RigidBodyWorld& bodies, const std::vector<EntityId>& entities)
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

    std::vector<Zoom::InspectMode> ZoomSessionAdapter::supportedModes() const
    {
        // Watch and Deep only change what a topic whose level is above Armed does: without one they would be modes in name only.
        const TopicRegistry& topics = telemetry_.topics();
        for (size_t i = 0; i < topics.size(); ++i) {
            if (topics.at(i).level() > TelemetryMode::Armed) return Zoom::allInspectModes();
        }
        return {Zoom::InspectMode::Armed};
    }

    void ZoomSessionAdapter::modeChanged(Zoom::InspectMode mode)
    {
        switch (mode) {
        case Zoom::InspectMode::Armed: telemetry_.setMode(TelemetryMode::Armed); break;
        case Zoom::InspectMode::Watch: telemetry_.setMode(TelemetryMode::Watch); break;
        case Zoom::InspectMode::Deep: telemetry_.setMode(TelemetryMode::Deep); break;
        }
    }

    uint64_t ZoomSessionAdapter::hash(Zoom::HashScope scope) const
    {
        const std::vector<EntityId> entities = entitiesInOrder(scene_);
        Zoom::Hasher hash;
        if (scope == Zoom::HashScope::World || scope == Zoom::HashScope::All) hashWorld(hash, scene_, entities);
        if (scope == Zoom::HashScope::Physics || scope == Zoom::HashScope::All) hashPhysics(hash, bodies_, entities);
        return hash.value();
    }

} // Lens::Internal
