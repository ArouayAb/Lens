// Tests of Shapes.
#include <doctest/doctest.h>

#include "engine/AssetsImpl.hpp"
#include <lens/core/Shapes.hpp>

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a cube has 24 vertices, 12 triangles and unit normals")
{
    const MeshData cube = makeCube(2.0f);
    CHECK(cube.vertices.size() == 24);
    CHECK(cube.indices.size() == 36);
    for (uint32_t index : cube.indices) CHECK(index < cube.vertices.size());
    for (const Vertex& vertex : cube.vertices) {
        CHECK(length(vertex.normal) == doctest::Approx(1.0f));
        CHECK(std::abs(vertex.position.x) == doctest::Approx(1.0f));
    }
}

TEST_CASE("the checkerboard marks its top-left cell red")
{
    const ImageData image = makeCheckerboard(64, 8);
    REQUIRE(image.pixels.size() == 64u * 64u * 4u);
    CHECK(image.pixels[0] == 220);
    CHECK(image.pixels[1] == 40);
    CHECK(image.pixels[8 * 4] != 220); // 8 pixels to the right is another cell
}

TEST_CASE("a sphere's triangles all face outwards")
{
    const MeshData sphere = makeSphere(2.0f, 12, 6);
    int checked = 0;
    for (size_t i = 0; i + 2 < sphere.indices.size(); i += 3) {
        const Vec3 a = sphere.vertices[sphere.indices[i]].position;
        const Vec3 b = sphere.vertices[sphere.indices[i + 1]].position;
        const Vec3 c = sphere.vertices[sphere.indices[i + 2]].position;
        const Vec3 faceNormal = cross(b - a, c - a);
        if (length(faceNormal) < 1e-6f) continue; // the triangles at the poles have no area
        CHECK(dot(faceNormal, a + b + c) > 0.0f);
        ++checked;
    }
    CHECK(checked > 100);
    for (const Vertex& vertex : sphere.vertices) {
        CHECK(length(vertex.position) == doctest::Approx(2.0f));
        CHECK(length(vertex.normal) == doctest::Approx(1.0f));
    }
}
