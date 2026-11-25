#include "engine/Material.hpp"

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

    Rhi::TextureDesc textureDesc(const ImageData& image, const TextureOptions& options)
    {
        Rhi::TextureDesc desc;
        desc.width = image.width;
        desc.height = image.height;
        desc.format = Rhi::Format::Rgba8Srgb; // colour data: the GPU converts from sRGB when sampling
        desc.mipLevels = options.mipmaps ? 0 : 1; // 0 = the full chain
        desc.sampler.filter = toRhi(options.filter);
        // With a nearest filter the mip levels are chosen, not blended, so pixel art stays crisp.
        desc.sampler.mipFilter = toRhi(options.filter);
        desc.sampler.wrapU = toRhi(options.wrapU);
        desc.sampler.wrapV = toRhi(options.wrapV);
        desc.sampler.anisotropy = options.anisotropy < 1.0f ? 1.0f : options.anisotropy;
        return desc;
    }

    Material::Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const ImageData& baseColor, const TextureOptions& options) :
        baseColor_(device.createTexture(textureDesc(baseColor, options), baseColor.pixels.data()))
    {
        const Rhi::BindGroupEntry entry{0, nullptr, baseColor_.get()};
        bindGroup_ = device.createBindGroup(layout, {&entry, 1});
    }

} // Lens::Internal
