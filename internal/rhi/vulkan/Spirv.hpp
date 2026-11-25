#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace Lens::Rhi::Vulkan::utils {

    // Reads a compiled SPIR-V shader. SPIR-V is a stream of 32-bit words, so the result is uint32_t,
    // which also guarantees the alignment Vulkan requires.
    [[nodiscard]] std::vector<uint32_t> readSpirv(const std::filesystem::path& path);

} // Lens::Rhi::Vulkan::utils
