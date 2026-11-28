#pragma once

#include <lens/scene/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <map>
#include <memory>
#include "engine/scene/SceneImpl.hpp"
#include "platform/files/ImageIO.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What has been baked for the light probe volumes of a scene: for each volume (by its entity) the texture of its probes (see ProbeMath: six RGBE texels a probe), the volume it was baked for and where it
    // was. The renderer reads the one that is in use; the engine puts them in when a bake is done and takes them away when asked.
    class LightProbes : Immovable {
    public:
        explicit LightProbes(Rhi::Device& device);

        struct Baked {
            std::unique_ptr<Rhi::Texture> texture;
            LightProbeVolume volume; // as it was when baked
            Vec3 center;             // where its middle was
            uint64_t bytes{0};
            uint64_t generation{0}; // different for every texture made, so a texture that took the place of another (maybe at the same address) is noticed
        };

        // Keeps a baked volume for `entity`: `probes` is the picture of its probes (ProbeMath's probeImage), which is made a texture. Replaces what the entity had.
        void set(EntityId entity, const LightProbeVolume& volume, const Vec3& center, const HdrImage& probes);

        // Forgets everything (the GPU is waited for: frames in flight may read the textures).
        void clear();

        // The baked volume to use for a frame: the first, by entity, that is still in the scene, has not moved, and has the size and the number of probes it was baked with (its intensity may have changed:
        // it is applied when drawing). Null when there is none.
        [[nodiscard]] const Baked* active(const SceneImpl& scene) const;

        // The intensity that the scene says for a volume's entity now (0 for one that is gone).
        [[nodiscard]] static float intensityOf(const SceneImpl& scene, EntityId entity);

        [[nodiscard]] size_t volumeCount() const noexcept { return volumes_.size(); }
        // Whether something is baked for the entity.
        [[nodiscard]] bool has(EntityId entity) const { return volumes_.count(entity.id) != 0; }
        // The entity the active volume belongs to; a null id when none is active.
        [[nodiscard]] EntityId activeEntity(const SceneImpl& scene) const;
        [[nodiscard]] uint64_t bytes() const noexcept;

    private:
        uint64_t generations_{0};
        Rhi::Device& device_;
        std::map<uint32_t, Baked> volumes_; // by entity, in order
    };

} // Lens::Internal
