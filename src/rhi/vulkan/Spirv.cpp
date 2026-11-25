#include <lens/rhi/vulkan/Spirv.hpp>

#include <fstream>
#include <stdexcept>
#include <string>

namespace Lens::Rhi::Vulkan::utils {

    std::vector<uint32_t> readSpirv(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::ate | std::ios::binary);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open shader file: " + path.string());
        }

        const auto byteSize = static_cast<size_t>(file.tellg());
        if (byteSize == 0 || byteSize % sizeof(uint32_t) != 0) {
            throw std::runtime_error("Not a valid SPIR-V file: " + path.string());
        }

        std::vector<uint32_t> words(byteSize / sizeof(uint32_t));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(words.data()), static_cast<std::streamsize>(byteSize));
        return words;
    }

} // Lens::Rhi::Vulkan::utils
