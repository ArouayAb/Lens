#pragma once

#include <lens/assets/Assets.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <optional>
#include <string>
#include "engine/environment/SphericalHarmonics.hpp"
#include "platform/files/ImageIO.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The sides of the cube the sky is kept in, and of the blurred copies: the sky is drawn as the background from the first, shiny things reflect
    // the second (its levels are the same sky blurred for rougher and rougher surfaces, from level 0 for a mirror to the last for chalk).
    inline constexpr uint32_t environmentSkySize = 256;
    inline constexpr uint32_t environmentSpecularSize = 128;
    inline constexpr uint32_t environmentSpecularLevels = 6; // 128, 64, 32, 16, 8 and 4 pixels

    // The sky around a scene. It knows where it comes from (a few colours, or a picture), the nine numbers of the light it gives surfaces
    // (worked out when it is made), and the two cubes on the GPU. The cubes are empty until a frame draws them: see EnvironmentBuilder.
    class Environment : Immovable {
    public:
        // A sky made from a few colours.
        Environment(Rhi::Device& device, const SkyDesc& sky, std::string name);
        // A sky from a picture of all of it, an equirectangular HDR image; its light is multiplied by `intensity`.
        Environment(Rhi::Device& device, const HdrImage& image, float intensity, std::string name);

        [[nodiscard]] const std::string& name() const noexcept { return name_; }
        [[nodiscard]] const ShCoefficients& sh() const noexcept { return sh_; }

        // The made-up sky this was made from; nothing when it came from a picture.
        [[nodiscard]] const std::optional<SkyDesc>& sky() const noexcept { return sky_; }
        // The picture as a texture (RGBE bytes, see encodeRgbe); null for a made-up sky.
        [[nodiscard]] const Rhi::Texture* equirect() const noexcept { return equirect_.get(); }
        [[nodiscard]] float intensity() const noexcept { return intensity_; }

        [[nodiscard]] Rhi::RenderTexture& skyCube() const noexcept { return *skyCube_; }
        [[nodiscard]] Rhi::RenderTexture& specularCube() const noexcept { return *specularCube_; }

        // Whether a frame has drawn the cubes. They are drawn once, by the first renderer that draws a frame with this environment in the scene.
        [[nodiscard]] bool built() const noexcept { return built_; }
        void markBuilt() noexcept { built_ = true; }

        // Bind groups over the sky cube (for blurring it) and over the picture (for turning it into the cube), made by the builder when it needs them.
        void setSkyGroup(std::unique_ptr<Rhi::BindGroup> group) { skyGroup_ = std::move(group); }
        void setEquirectGroup(std::unique_ptr<Rhi::BindGroup> group) { equirectGroup_ = std::move(group); }
        [[nodiscard]] const Rhi::BindGroup* skyGroup() const noexcept { return skyGroup_.get(); }
        [[nodiscard]] const Rhi::BindGroup* equirectGroup() const noexcept { return equirectGroup_.get(); }

        // Memory of the cubes (and the picture) on the GPU, in bytes.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        void makeCubes();

        Rhi::Device& device_;
        std::string name_;
        std::optional<SkyDesc> sky_;
        float intensity_{1.0f};
        ShCoefficients sh_;
        std::unique_ptr<Rhi::Texture> equirect_;
        std::unique_ptr<Rhi::RenderTexture> skyCube_;
        std::unique_ptr<Rhi::RenderTexture> specularCube_;
        std::unique_ptr<Rhi::BindGroup> skyGroup_;
        std::unique_ptr<Rhi::BindGroup> equirectGroup_;
        bool built_{false};
        uint64_t bytes_{0};
    };

} // Lens::Internal
