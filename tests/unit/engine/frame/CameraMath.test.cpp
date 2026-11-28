// Tests of CameraMath: the view and projection of a camera.
#include <doctest/doctest.h>

#include "engine/frame/CameraMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the camera's projection keeps proportions when the aspect ratio changes")
{
    const Camera camera;
    const Mat4 square = camera.projection(1.0f);
    const Mat4 wide = camera.projection(2.0f);

    CHECK(wide[0][0] == doctest::Approx(square[0][0] / 2.0f)); // a wider image squeezes X
    CHECK(wide[1][1] == doctest::Approx(square[1][1]));
    CHECK(square[1][1] < 0.0f); // Vulkan's clip space has Y pointing down, so the projection flips it
}
