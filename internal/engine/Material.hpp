#pragma once

#include <lens/Assets.hpp>
#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include "rhi/Device.hpp"
#include <memory>

namespace Lens::Internal {

    // The description of a colour texture for the rendering interface, from an image and the user's options.
    [[nodiscard]] Rhi::TextureDesc textureDesc(const ImageData& image, const TextureOptions& options);

    // What a surface looks like. For now: a base colour texture.
    class Material : Immovable {
    public:
        Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const ImageData& baseColor, const TextureOptions& options = {});

        // Memory of the texture with all its mip levels.
        [[nodiscard]] uint64_t textureBytes() const;

        // The bind group a draw call binds (set 1) to use this material.
        [[nodiscard]] const Rhi::BindGroup& bindGroup() const noexcept { return *bindGroup_; }

    private:
        std::unique_ptr<Rhi::Texture> baseColor_;
        std::unique_ptr<Rhi::BindGroup> bindGroup_;
    };

} // Lens::Internal
