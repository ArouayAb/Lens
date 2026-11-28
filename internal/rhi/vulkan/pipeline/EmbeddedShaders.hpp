#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Lens::Rhi::Vulkan {

    // One compiled shader whose bytes are part of the library itself (see cmake/EmbedShaders.cmake).
    struct EmbeddedShader {
        const char* name; // e.g. "mesh.vert"
        const unsigned char* data;
        size_t size;
    };

    // The generated table of every embedded shader (defined in the generated EmbeddedShaderData.cpp).
    extern const EmbeddedShader embeddedShaderTable[];
    extern const size_t embeddedShaderCount;

    // The SPIR-V words of the shader with this name, for example embeddedSpirv("mesh.vert").
    // SPIR-V is a stream of 32-bit words; the result is copied into a uint32_t vector, which also guarantees the
    // alignment Vulkan requires. Throws std::out_of_range, listing the known names, if there is no such shader.
    [[nodiscard]] std::vector<uint32_t> embeddedSpirv(std::string_view name);

} // Lens::Rhi::Vulkan
