#include "engine/runtime/ZoomAdapter.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>
#include "platform/files/ImageIO.hpp"
#include "util/files/Pixels.hpp"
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

        // The size of a picture when there is no window to take it from.
        constexpr uint32_t fallbackPictureWidth = 1280;
        constexpr uint32_t fallbackPictureHeight = 720;

    } // namespace

    std::vector<Zoom::InspectMode> ZoomAdapter::supportedModes() const
    {
        // Watch and Deep only change what a topic whose level is above Armed does: without one they would be modes in name only.
        const TopicRegistry& topics = telemetry_.topics();
        for (size_t i = 0; i < topics.size(); ++i) {
            if (topics.at(i).level() > TelemetryMode::Armed) return Zoom::allInspectModes();
        }
        return {Zoom::InspectMode::Armed};
    }

    void ZoomAdapter::modeChanged(Zoom::InspectMode mode)
    {
        switch (mode) {
        case Zoom::InspectMode::Armed: telemetry_.setMode(TelemetryMode::Armed); break;
        case Zoom::InspectMode::Watch: telemetry_.setMode(TelemetryMode::Watch); break;
        case Zoom::InspectMode::Deep: telemetry_.setMode(TelemetryMode::Deep); break;
        }
    }

    uint64_t ZoomAdapter::hash(Zoom::HashScope scope) const
    {
        const std::vector<EntityId> entities = entitiesInOrder(scene_);
        Zoom::Hasher hash;
        if (scope == Zoom::HashScope::World || scope == Zoom::HashScope::All) hashWorld(hash, scene_, entities);
        if (scope == Zoom::HashScope::Physics || scope == Zoom::HashScope::All) hashPhysics(hash, bodies_, entities);
        return hash.value();
    }

    std::string ZoomAdapter::unsupportedReason() const
    {
        if (engine_.backend() == Backend::Null) return "this engine runs on the null backend, which draws nothing: start the program with a GPU backend (no --backend null)";
        return {};
    }

    Zoom::Image ZoomAdapter::capture(uint32_t width, uint32_t height)
    {
        Zoom::Image image;
        image.width = width;
        image.height = height;
        image.rgba.resize(rgbaByteCount(width, height));
        if (!engine_.renderToImage({static_cast<int>(width), static_cast<int>(height)}, image.rgba.data(), image.rgba.size())) throw std::runtime_error(lastError());
        return image;
    }

    Zoom::Size ZoomAdapter::defaultSize() const
    {
        if (window_ != nullptr) {
            const SizeI size = window_->size();
            if (size.width > 0 && size.height > 0) return {static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
        }
        return {fallbackPictureWidth, fallbackPictureHeight};
    }

    std::vector<uint8_t> ZoomAdapter::encodePng(const Zoom::Image& image) const
    {
        ImageData data;
        data.width = image.width;
        data.height = image.height;
        data.pixels = image.rgba;
        return Lens::encodePng(data);
    }

    nlohmann::json ZoomAdapter::frameStats() const
    {
        using Json = nlohmann::json;
        const EngineStats& s = engine_.stats();
        Json passes = Json::array();
        for (uint32_t i = 0; i < s.passCount && i < maxPassStats; ++i) {
            passes.push_back({{"name", s.passes[i].name}, {"drawCalls", s.passes[i].drawCalls}, {"triangles", s.passes[i].triangles}, {"entitiesSeen", s.passes[i].entitiesSeen}, {"entitiesDrawn", s.passes[i].entitiesDrawn}});
        }
        Json gpu = Json::array();
        for (uint32_t i = 0; i < s.gpuPassCount && i < maxGpuPasses; ++i) gpu.push_back({{"name", s.gpuPasses[i].name}, {"milliseconds", s.gpuPasses[i].milliseconds}});
        return {{"frames", s.frame},
                {"fps", s.fps},
                {"frameMs", {{"latest", s.frameTime.latest}, {"average", s.frameTime.average}, {"minimum", s.frameTime.minimum}, {"maximum", s.frameTime.maximum}, {"onePercentLow", s.frameTime.onePercentLow}}},
                {"stagesMs", {{"events", s.stages.events}, {"entities", s.stages.entities}, {"acquire", s.stages.acquire}, {"record", s.stages.record}, {"present", s.stages.present}}},
                {"gpuPasses", gpu},
                {"drawCalls", s.drawCalls},
                {"triangles", s.triangles},
                {"passes", passes},
                {"entities", s.entities},
                {"meshes", s.meshes},
                {"materials", s.materials},
                {"memory", {{"gpuUsed", s.memory.gpuUsed}, {"gpuBudget", s.memory.gpuBudget}, {"meshBytes", s.memory.meshBytes}, {"textureBytes", s.memory.textureBytes}, {"process", s.memory.process}}},
                {"physics", {{"bodies", s.physics.bodies}, {"awakeBodies", s.physics.awakeBodies}, {"steps", s.physics.steps}, {"stepMs", s.physics.stepMs}, {"threads", s.physics.threads}}},
                {"cpuLoad", s.cpuLoad}};
    }

} // Lens::Internal
