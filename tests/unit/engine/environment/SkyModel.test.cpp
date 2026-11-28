// Tests of SkyModel: the light of a made-up sky in every direction.
#include <doctest/doctest.h>

#include "engine/environment/SkyModel.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    SkyDesc plain()
    {
        SkyDesc sky;
        sky.zenith = {0.0f, 0.0f, 1.0f};
        sky.horizon = {1.0f, 1.0f, 1.0f};
        sky.ground = {0.2f, 0.1f, 0.0f};
        return sky;
    }

} // namespace

TEST_CASE("the sky is the horizon colour at eye level, the zenith colour straight up and the ground colour straight down")
{
    const SkyDesc sky = plain();
    CHECK(skyRadiance(sky, {1, 0, 0}).x == doctest::Approx(1.0f));
    CHECK(skyRadiance(sky, {0, 0, -1}).y == doctest::Approx(1.0f));
    CHECK(skyRadiance(sky, {0, 1, 0}).z == doctest::Approx(1.0f));
    CHECK(skyRadiance(sky, {0, 1, 0}).x == doctest::Approx(0.0f));
    CHECK(skyRadiance(sky, {0, -1, 0}).x == doctest::Approx(0.2f));
    CHECK(skyRadiance(sky, {0, -1, 0}).y == doctest::Approx(0.1f));
}

TEST_CASE("between the horizon and the top the colour moves smoothly, quickly at first")
{
    const SkyDesc sky = plain();
    const float low = skyRadiance(sky, normalize(Vec3{1.0f, 0.1f, 0.0f})).x;
    const float high = skyRadiance(sky, normalize(Vec3{1.0f, 1.0f, 0.0f})).x;
    CHECK(low < 1.0f);
    CHECK(low > high);   // red fades as the sky goes to blue
    CHECK(high > 0.0f);
}

TEST_CASE("the intensity multiplies all of the light")
{
    SkyDesc sky = plain();
    const Vec3 base = skyRadiance(sky, {0.6f, 0.3f, 0.2f});
    sky.intensity = 2.5f;
    const Vec3 brighter = skyRadiance(sky, {0.6f, 0.3f, 0.2f});
    CHECK(brighter.x == doctest::Approx(base.x * 2.5f));
    CHECK(brighter.z == doctest::Approx(base.z * 2.5f));
}

TEST_CASE("the glow is on the side of the sky the sun is on, and only when it is asked for")
{
    SkyDesc sky = plain();
    sky.sunDirection = {0.0f, -1.0f, 0.0f}; // the light travels down: the sun is straight up
    const Vec3 without = skyRadiance(sky, {0, 1, 0});
    sky.sunGlowStrength = 2.0f;
    sky.sunGlow = {1.0f, 0.0f, 0.0f};
    const Vec3 glowing = skyRadiance(sky, {0, 1, 0});
    CHECK(glowing.x == doctest::Approx(without.x + 2.0f)); // full glow where the sun is
    CHECK(glowing.y == doctest::Approx(without.y));
    CHECK(skyRadiance(sky, {0, -1, 0}).x == doctest::Approx(0.2f)); // none on the other side
    CHECK(skyRadiance(sky, {1, 0, 0}).x == doctest::Approx(1.0f));  // and none at right angles (a high power: it falls away quickly)
}
