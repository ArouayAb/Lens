#pragma once

#include <lens/common/Geometry.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>

namespace Lens::Engine {

    // What a surface looks like. For now: a base colour texture.
    class Material : Immovable {
    public:
        Material(Rhi::Device& device, const Rhi::BindGroupLayout& layout, const ImageData& baseColor);

        // The bind group a draw call binds (set 1) to use this material.
        [[nodiscard]] const Rhi::BindGroup& bindGroup() const noexcept { return *bindGroup_; }

    private:
        std::unique_ptr<Rhi::Texture> baseColor_;
        std::unique_ptr<Rhi::BindGroup> bindGroup_;
    };

} // Lens::Engine
