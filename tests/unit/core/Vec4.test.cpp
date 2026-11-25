// Tests of the Vec4 type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Vec4.hpp>

using namespace Lens;

TEST_CASE("Vec4 basics")
{
    const Vec4 v{1, 2, 3, 4};
    CHECK(v.xyz() == Vec3{1, 2, 3});
    CHECK(dot(v, v) == 30.0f);
    CHECK(v * 2.0f == Vec4{2, 4, 6, 8});
    CHECK(v + v == Vec4{2, 4, 6, 8});
    CHECK(Vec4{Vec3{1, 2, 3}, 1.0f} == Vec4{1, 2, 3, 1});
    CHECK(v[3] == 4.0f);
}

TEST_CASE("the layout of the vector types is what the GPU expects")
{
    static_assert(sizeof(Vec2) == 2 * sizeof(float));
    static_assert(sizeof(Vec3) == 3 * sizeof(float));
    static_assert(sizeof(Vec4) == 4 * sizeof(float));
    static_assert(sizeof(Quat) == 4 * sizeof(float));
    static_assert(sizeof(Mat4) == 16 * sizeof(float));
    static_assert(std::is_trivially_copyable_v<Vec3> && std::is_standard_layout_v<Vec3>);
    static_assert(std::is_trivially_copyable_v<Mat4> && std::is_standard_layout_v<Mat4>);
}
