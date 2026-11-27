#pragma once

#include <cstddef>
#include <cstdint>

namespace Lens::Internal {

    // The numbers of one material, as the shader reads them (set 1, binding 0 in mesh.frag). Four groups of four, std140.
    struct MaterialUniforms {
        float baseColor[4];       // rgb: factor in linear light, a: opacity
        float emissive[3];        // linear light
        float normalScale;
        float metallic;
        float roughness;
        float occlusionStrength;
        float alphaCutoff;
        uint32_t alphaMode;       // 0 opaque, 1 mask, 2 blend
        uint32_t padding[3];
    };
    static_assert(sizeof(MaterialUniforms) == 64, "MaterialData in mesh.frag is four vec4s");
    static_assert(offsetof(MaterialUniforms, emissive) == 16 && offsetof(MaterialUniforms, metallic) == 32 &&
                          offsetof(MaterialUniforms, alphaMode) == 48,
                  "the members must line up with the std140 layout of MaterialData");

} // Lens::Internal
