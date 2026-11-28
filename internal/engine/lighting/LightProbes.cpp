#include "engine/lighting/LightProbes.hpp"

#include <cmath>

namespace Lens::Internal {

    LightProbes::LightProbes(Rhi::Device& device) : device_(device) {}

    void LightProbes::set(EntityId entity, const LightProbeVolume& volume, const Vec3& center, const HdrImage& probes)
    {
        const std::vector<uint8_t> bytes = encodeRgbe(probes);
        Rhi::TextureDesc desc;
        desc.width = probes.width;
        desc.height = probes.height;
        desc.format = Rhi::Format::Rgba8Unorm; // the bytes are numbers, not colours: no sRGB
        desc.mipLevels = 1;
        desc.sampler = {Rhi::FilterMode::Nearest, Rhi::FilterMode::Nearest, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::ClampToEdge, 1.0f}; // the shader blends the probes itself, on light
        Baked baked;
        baked.texture = device_.createTexture(desc, bytes.data());
        baked.volume = volume;
        baked.center = center;
        baked.bytes = bytes.size();
        baked.generation = ++generations_;
        const auto found = volumes_.find(entity.id);
        if (found != volumes_.end()) device_.waitIdle(); // frames in flight may read the texture that goes
        volumes_[entity.id] = std::move(baked);
    }

    void LightProbes::clear()
    {
        if (volumes_.empty()) return;
        device_.waitIdle();
        volumes_.clear();
    }

    const LightProbes::Baked* LightProbes::active(const SceneImpl& scene) const
    {
        for (const auto& [id, baked] : volumes_) {
            const EntityId entity{id};
            if (!scene.exists(entity) || !scene.hasLightProbeVolume(entity)) continue;
            const LightProbeVolume now = scene.lightProbeVolume(entity);
            const Vec3 center = scene.worldTransform(entity).position;
            const bool same = now.size == baked.volume.size && now.countX == baked.volume.countX && now.countY == baked.volume.countY && now.countZ == baked.volume.countZ;
            const bool where = center.x == baked.center.x && center.y == baked.center.y && center.z == baked.center.z;
            if (same && where) return &baked;
        }
        return nullptr;
    }

    float LightProbes::intensityOf(const SceneImpl& scene, EntityId entity)
    {
        return scene.exists(entity) && scene.hasLightProbeVolume(entity) ? scene.lightProbeVolume(entity).intensity : 0.0f;
    }

    EntityId LightProbes::activeEntity(const SceneImpl& scene) const
    {
        const Baked* baked = active(scene);
        if (baked == nullptr) return {};
        for (const auto& [id, candidate] : volumes_) {
            if (&candidate == baked) return EntityId{id};
        }
        return {};
    }

    uint64_t LightProbes::bytes() const noexcept
    {
        uint64_t total = 0;
        for (const auto& [id, baked] : volumes_) total += baked.bytes;
        return total;
    }

} // Lens::Internal
