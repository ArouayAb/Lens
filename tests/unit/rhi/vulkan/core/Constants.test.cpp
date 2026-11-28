// Tests of Constants: compile-time switches of the Vulkan backend.
#include <doctest/doctest.h>

#include "rhi/vulkan/core/Constants.hpp"

using namespace Lens::Rhi::Vulkan;

TEST_CASE("validation layers are on in debug builds and off in release builds")
{
#ifdef NDEBUG
    CHECK_FALSE(constants::enable_Validation_Layers);
#else
    CHECK(constants::enable_Validation_Layers);
#endif
}
