#include "rhi/vulkan/EmbeddedShaders.hpp"
#include "util/Log.hpp"

#include <cstring>
#include <stdexcept>
#include <string>

namespace Lens::Rhi::Vulkan {

    std::vector<uint32_t> embeddedSpirv(std::string_view name)
    {
        LENS_LOG_BEGIN(debug, "embeddedSpirv", name);
        std::string known;
        for (size_t i = 0; i < embeddedShaderCount; ++i) {
            const EmbeddedShader& shader = embeddedShaderTable[i];
            if (name == shader.name) {
                if (shader.size == 0 || shader.size % sizeof(uint32_t) != 0) {
                    throw std::runtime_error("Embedded shader '" + std::string(name) + "' is not valid SPIR-V");
                }
                std::vector<uint32_t> words(shader.size / sizeof(uint32_t));
                std::memcpy(words.data(), shader.data, shader.size);
                { LENS_LOG_END(debug, "embeddedSpirv", words); return words; }
            }
            known += (known.empty() ? "" : ", ") + std::string(shader.name);
        }
        throw std::out_of_range("Unknown shader '" + std::string(name) + "'. Known shaders: " + known);
    }

} // Lens::Rhi::Vulkan
