#include <lens/engine/Material.hpp>

namespace Lens::Engine {

    Material::Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const ImageData& baseColor) :
        baseColor_(device.createTexture({baseColor.width, baseColor.height, Rhi::Format::Rgba8Srgb}, baseColor.pixels.data()))
    {
        const Rhi::BindGroupEntry entry{0, nullptr, baseColor_.get()};
        bindGroup_ = device.createBindGroup(layout, {&entry, 1});
    }

} // Lens::Engine
