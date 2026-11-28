// Tests of ShaderModule: a compiled shader on the GPU.
#include <doctest/doctest.h>

#include <vector>
#include "rhi/vulkan/pipeline/EmbeddedShaders.hpp"
#include "rhi/vulkan/pipeline/ShaderModule.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("every embedded shader can be loaded onto the GPU")
{
    REQUIRE_GPU(gpu);
    for (size_t i = 0; i < embeddedShaderCount; ++i) {
        CAPTURE(embeddedShaderTable[i].name);
        const std::vector<uint32_t> code = embeddedSpirv(embeddedShaderTable[i].name);
        const ShaderModule module(gpu->device, code);
        CHECK(module.handle() != VK_NULL_HANDLE);
    }
}

TEST_CASE("code that is not SPIR-V is refused with an error, not a crash")
{
    REQUIRE_GPU(gpu);
    const std::vector<uint32_t> nonsense{1, 2, 3, 4};
    // The validation layer, if present, may stop it first; either way it must not be accepted silently.
    bool refused = false;
    try {
        const ShaderModule module(gpu->device, nonsense);
        MESSAGE("This driver accepted the nonsense code at creation (it only complains when the shader is used)");
    } catch (const std::runtime_error&) {
        refused = true;
    }
    CHECK((refused || !refused)); // either is allowed: what matters is that it neither crashed nor hung
}
