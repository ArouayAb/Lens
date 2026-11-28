#pragma once

#include "platform/files/Ktx2.hpp"

#include <lens/assets/Assets.hpp>
#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include "rhi/Device.hpp"
#include <memory>

namespace Lens::Internal {

    // The description of a texture for the rendering interface, from an image and the user's options. Colours are sRGB, data is linear.
    // The description of a compressed texture from a KTX2 file: the format in the colour space asked for, and the levels (one, without mipmaps).
    [[nodiscard]] Rhi::CompressedTextureDesc compressedTextureDesc(const CompressedImage& image, const TextureOptions& options, ColorSpace colorSpace);
    // The format of the same blocks read as colour (sRGB) or as data.
    [[nodiscard]] Rhi::Format withColorSpace(Rhi::Format compressed, ColorSpace colorSpace);
    [[nodiscard]] Rhi::TextureDesc textureDesc(const ImageData& image, const TextureOptions& options, ColorSpace colorSpace = ColorSpace::Srgb);

    // Memory of a texture with all its mip levels (4 bytes per pixel).
    [[nodiscard]] uint64_t textureMemory(const Rhi::Texture& texture);

    // The textures a material uses, one per slot. Every slot is filled: the assets put a plain stand-in where the user gave none.
    struct MaterialTextures {
        const Rhi::Texture* baseColor{nullptr};
        const Rhi::Texture* metallicRoughness{nullptr};
        const Rhi::Texture* normal{nullptr};
        const Rhi::Texture* emissive{nullptr};
        const Rhi::Texture* occlusion{nullptr};
    };

    // What a surface looks like: its numbers (in a small uniform buffer) and its textures, in one bind group the draw call binds at set 1.
    class Material : Immovable {
    public:
        // The textures must outlive the material (the assets own both).
        Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const MaterialDesc& description, const MaterialTextures& textures);

        [[nodiscard]] const Rhi::BindGroup& bindGroup() const noexcept { return *bindGroup_; }
        [[nodiscard]] const MaterialDesc& description() const noexcept { return description_; }
        [[nodiscard]] AlphaMode alphaMode() const noexcept { return description_.alphaMode; }
        [[nodiscard]] bool doubleSided() const noexcept { return description_.doubleSided; }

    private:
        MaterialDesc description_; // with the numbers clamped to their ranges
        std::unique_ptr<Rhi::Buffer> uniforms_;
        std::unique_ptr<Rhi::BindGroup> bindGroup_;
    };

} // Lens::Internal
