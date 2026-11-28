// Tests of EmbeddedShaders: the shaders that are part of the library.
#include <doctest/doctest.h>

#include <stdexcept>
#include "rhi/vulkan/pipeline/EmbeddedShaders.hpp"

using namespace Lens;

TEST_CASE("the shaders are inside the library and are valid SPIR-V")
{
    for (const char* name : {"mesh.vert", "mesh.frag"}) {
        const std::vector<uint32_t> words = Rhi::Vulkan::embeddedSpirv(name);
        REQUIRE(words.size() > 5);
        CHECK(words[0] == 0x07230203u); // the SPIR-V magic number
    }
}

TEST_CASE("asking for a shader that does not exist lists the known ones")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(Rhi::Vulkan::embeddedSpirv("water.frag")), doctest::Contains("mesh.vert"), std::out_of_range);
}

TEST_CASE("the overlay shaders are inside the library")
{
    for (const char* name : {"overlay.vert", "overlay.frag"}) {
        const std::vector<uint32_t> words = Rhi::Vulkan::embeddedSpirv(name);
        REQUIRE(words.size() > 5);
        CHECK(words[0] == 0x07230203u);
    }
}
