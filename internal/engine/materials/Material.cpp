#include "engine/materials/Material.hpp"

#include <array>
#include "engine/materials/MaterialUniforms.hpp"

namespace Lens::Internal {

    namespace {

        Rhi::FilterMode toRhi(TextureFilter filter)
        {
            return filter == TextureFilter::Nearest ? Rhi::FilterMode::Nearest : Rhi::FilterMode::Linear;
        }

        Rhi::WrapMode toRhi(TextureWrap wrap)
        {
            switch (wrap) {
                case TextureWrap::Repeat: return Rhi::WrapMode::Repeat;
                case TextureWrap::Clamp: return Rhi::WrapMode::ClampToEdge;
                case TextureWrap::Mirror: return Rhi::WrapMode::MirroredRepeat;
            }
            return Rhi::WrapMode::Repeat;
        }

    } // namespace

    namespace {

        Rhi::SamplerDesc samplerDesc(const TextureOptions& options)
        {
            Rhi::SamplerDesc sampler;
            sampler.filter = toRhi(options.filter);
            // With a nearest filter the mip levels are chosen, not blended, so pixel art stays crisp.
            sampler.mipFilter = toRhi(options.filter);
            sampler.wrapU = toRhi(options.wrapU);
            sampler.wrapV = toRhi(options.wrapV);
            sampler.anisotropy = options.anisotropy < 1.0f ? 1.0f : options.anisotropy;
            return sampler;
        }

    } // namespace

    Rhi::TextureDesc textureDesc(const ImageData& image, const TextureOptions& options, ColorSpace colorSpace)
    {
        Rhi::TextureDesc desc;
        desc.width = image.width;
        desc.height = image.height;
        // Colour data: the GPU converts from sRGB when sampling. Data (normals, roughness ...) is read as it is.
        desc.format = colorSpace == ColorSpace::Srgb ? Rhi::Format::Rgba8Srgb : Rhi::Format::Rgba8Unorm;
        desc.mipLevels = options.mipmaps ? 0 : 1; // 0 = the full chain
        desc.sampler = samplerDesc(options);
        return desc;
    }

    Rhi::Format withColorSpace(Rhi::Format compressed, ColorSpace colorSpace)
    {
        // The blocks are the same either way: only how the GPU reads them differs.
        const bool srgb = colorSpace == ColorSpace::Srgb;
        switch (compressed) {
            case Rhi::Format::Astc4x4Srgb: case Rhi::Format::Astc4x4Unorm: return srgb ? Rhi::Format::Astc4x4Srgb : Rhi::Format::Astc4x4Unorm;
            case Rhi::Format::Astc6x6Srgb: case Rhi::Format::Astc6x6Unorm: return srgb ? Rhi::Format::Astc6x6Srgb : Rhi::Format::Astc6x6Unorm;
            default: return compressed;
        }
    }

    Rhi::CompressedTextureDesc compressedTextureDesc(const CompressedImage& image, const TextureOptions& options, ColorSpace colorSpace)
    {
        Rhi::CompressedTextureDesc desc;
        desc.width = image.width;
        desc.height = image.height;
        desc.format = withColorSpace(image.format, colorSpace);
        // Without mipmaps only the first level is used (the others are in the file for those who want them).
        desc.levels = image.levels;
        if (!options.mipmaps) desc.levels.resize(1);
        desc.sampler = samplerDesc(options);
        return desc;
    }

    uint64_t textureMemory(const Rhi::Texture& texture)
    {
        // The bytes of the format (a block of a compressed one); every level is half as wide and high as the one before.
        uint64_t total = 0;
        uint32_t width = texture.extent().width;
        uint32_t height = texture.extent().height;
        for (uint32_t level = 0; level < texture.mipLevels(); ++level) {
            total += Rhi::levelBytes(texture.format(), width, height);
            width = width > 1 ? width / 2 : 1;
            height = height > 1 ? height / 2 : 1;
        }
        return total;
    }

    Material::Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const MaterialDesc& description, const MaterialTextures& textures) :
        description_(description)
    {
        // Out-of-range numbers are brought back into range rather than rejected: a slider that overshoots should not break a material.
        const auto unit = [](float value) { return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value); };
        description_.metallic = unit(description_.metallic);
        description_.roughness = unit(description_.roughness);
        description_.occlusionStrength = unit(description_.occlusionStrength);
        description_.alphaCutoff = unit(description_.alphaCutoff);

        // Colour factors are given in linear light already (a Color holds linear values; see Color::toSrgb).
        MaterialUniforms data{};
        data.baseColor[0] = description_.baseColor.r;
        data.baseColor[1] = description_.baseColor.g;
        data.baseColor[2] = description_.baseColor.b;
        data.baseColor[3] = unit(description_.baseColor.a);
        data.emissive[0] = description_.emissive.r;
        data.emissive[1] = description_.emissive.g;
        data.emissive[2] = description_.emissive.b;
        data.normalScale = description_.normalScale;
        data.metallic = description_.metallic;
        data.roughness = description_.roughness;
        data.occlusionStrength = description_.occlusionStrength;
        data.alphaCutoff = description_.alphaCutoff;
        data.alphaMode = static_cast<uint32_t>(description_.alphaMode);

        uniforms_ = device.createBuffer({sizeof(MaterialUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
        uniforms_->write(&data, sizeof(data));

        const std::array<Rhi::BindGroupEntry, 6> entries{{
            {0, uniforms_.get(), nullptr},
            {1, nullptr, textures.baseColor},
            {2, nullptr, textures.metallicRoughness},
            {3, nullptr, textures.normal},
            {4, nullptr, textures.emissive},
            {5, nullptr, textures.occlusion},
        }};
        bindGroup_ = device.createBindGroup(layout, {entries.data(), entries.size()});
    }

} // Lens::Internal
