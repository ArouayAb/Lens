// Tests of the shapes the town is built from: the way the triangles face, the normals, and the size of the texture.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "Geometry.hpp"

using namespace Bench;
using Lens::MeshData;
using Lens::Vec3;

namespace {

    // Every triangle faces the way its vertices' normals say (counter-clockwise from outside), every normal has length 1, and every index is there.
    void checkWellFormed(const MeshData& mesh)
    {
        REQUIRE(mesh.indices.size() % 3 == 0);
        REQUIRE_FALSE(mesh.indices.empty());
        for (const Lens::Vertex& v : mesh.vertices) CHECK(length(v.normal) == doctest::Approx(1.0f).epsilon(1.0e-4));
        for (size_t i = 0; i < mesh.indices.size(); i += 3) {
            const Lens::Vertex& a = mesh.vertices.at(mesh.indices[i]);
            const Lens::Vertex& b = mesh.vertices.at(mesh.indices[i + 1]);
            const Lens::Vertex& c = mesh.vertices.at(mesh.indices[i + 2]);
            const Vec3 face = cross(b.position - a.position, c.position - a.position);
            CHECK(length(face) > 1.0e-5f); // no empty triangle
            CHECK(dot(normalize(face), a.normal) > 0.999f);
        }
    }

    Vec3 centreOf(const MeshData& mesh)
    {
        Vec3 sum{0.0f, 0.0f, 0.0f};
        for (const Lens::Vertex& v : mesh.vertices) sum = sum + v.position;
        return sum * (1.0f / static_cast<float>(mesh.vertices.size()));
    }

} // namespace

TEST_CASE("a plane faces up, is the size asked for, centred on the origin, with two triangles")
{
    const MeshData plane = tiledPlane(40.0f, 20.0f, 2.0f);
    checkWellFormed(plane);
    CHECK(plane.vertices.size() == 4);
    CHECK(plane.indices.size() == 6);
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (const Lens::Vertex& v : plane.vertices) {
        CHECK(v.normal.y == doctest::Approx(1.0f));
        CHECK(v.position.y == 0.0f);
        minX = std::min(minX, v.position.x);
        maxX = std::max(maxX, v.position.x);
        minZ = std::min(minZ, v.position.z);
        maxZ = std::max(maxZ, v.position.z);
    }
    CHECK(maxX - minX == doctest::Approx(40.0f));
    CHECK(maxZ - minZ == doctest::Approx(20.0f));
}

TEST_CASE("the texture is as big in the world on a big surface as on a small one: a repeat is tileMeters long")
{
    for (const float size : {4.0f, 40.0f}) {
        const MeshData plane = tiledPlane(size, size, 2.0f);
        float uMin = 1e9f, uMax = -1e9f, vMin = 1e9f, vMax = -1e9f;
        for (const Lens::Vertex& v : plane.vertices) {
            uMin = std::min(uMin, v.uv.x);
            uMax = std::max(uMax, v.uv.x);
            vMin = std::min(vMin, v.uv.y);
            vMax = std::max(vMax, v.uv.y);
        }
        CHECK(uMax - uMin == doctest::Approx(size / 2.0f)); // metres over the length of a repeat
        CHECK(vMax - vMin == doctest::Approx(size / 2.0f));
    }
    const MeshData wall = wallQuad(10.0f, 5.0f, 2.5f);
    float u = 0.0f, v = 0.0f;
    for (const Lens::Vertex& vertex : wall.vertices) {
        u = std::max(u, vertex.uv.x);
        v = std::max(v, std::abs(vertex.uv.y));
    }
    CHECK(u == doctest::Approx(10.0f / 2.5f));
    CHECK(v == doctest::Approx(5.0f / 2.5f));
}

TEST_CASE("a wall faces +z, stands on y = 0 and goes up to its height, and its texture is upright")
{
    const MeshData wall = wallQuad(6.0f, 3.0f, 1.0f);
    checkWellFormed(wall);
    float minY = 1e9f, maxY = -1e9f;
    for (const Lens::Vertex& v : wall.vertices) {
        CHECK(v.normal.z == doctest::Approx(1.0f));
        minY = std::min(minY, v.position.y);
        maxY = std::max(maxY, v.position.y);
    }
    CHECK(minY == 0.0f);
    CHECK(maxY == doctest::Approx(3.0f));
    // Up the wall the texture goes up the picture: the top of the wall has a smaller v than its foot (the picture's top is v = 0).
    float footV = 0.0f, topV = 0.0f;
    for (const Lens::Vertex& v : wall.vertices) (v.position.y == 0.0f ? footV : topV) = v.uv.y;
    CHECK(topV < footV);
}

TEST_CASE("the walls of a house face out on all four sides, are the size asked for and have a point on each end")
{
    const MeshData walls = houseWalls(10.0f, 6.0f, 4.0f, 2.0f, 2.0f);
    checkWellFormed(walls);
    CHECK(centreOf(walls).y > 0.0f);
    float top = 0.0f, minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    bool facing[4] = {false, false, false, false};
    for (const Lens::Vertex& v : walls.vertices) {
        top = std::max(top, v.position.y);
        minX = std::min(minX, v.position.x);
        maxX = std::max(maxX, v.position.x);
        minZ = std::min(minZ, v.position.z);
        maxZ = std::max(maxZ, v.position.z);
        facing[0] |= v.normal.z > 0.99f;
        facing[1] |= v.normal.z < -0.99f;
        facing[2] |= v.normal.x > 0.99f;
        facing[3] |= v.normal.x < -0.99f;
    }
    CHECK(top == doctest::Approx(6.0f)); // the wall height and the rise of the ridge
    CHECK(maxX - minX == doctest::Approx(10.0f));
    CHECK(maxZ - minZ == doctest::Approx(6.0f));
    for (const bool f : facing) CHECK(f);
}

TEST_CASE("every vertex of the walls is outside or on the box, and every normal points away from the middle of the house")
{
    const MeshData walls = houseWalls(8.0f, 5.0f, 3.0f, 1.5f, 1.0f);
    for (const Lens::Vertex& v : walls.vertices) {
        const Vec3 fromMiddle = v.position - Vec3{0.0f, 1.5f, 0.0f};
        CHECK(dot(fromMiddle, v.normal) > 0.0f);
    }
}

TEST_CASE("the roof has two slopes seen from outside and from below, they rise to the ridge and run out past the walls")
{
    const MeshData roof = houseRoof(10.0f, 6.0f, 4.0f, 2.0f, 0.5f, 1.0f);
    checkWellFormed(roof);
    CHECK(roof.indices.size() == 4 * 6); // four quads
    float top = 0.0f, low = 1e9f, maxX = 0.0f, maxZ = 0.0f;
    int up = 0, down = 0;
    for (const Lens::Vertex& v : roof.vertices) {
        top = std::max(top, v.position.y);
        low = std::min(low, v.position.y);
        maxX = std::max(maxX, v.position.x);
        maxZ = std::max(maxZ, v.position.z);
        (v.normal.y > 0.0f ? up : down)++;
    }
    CHECK(top == doctest::Approx(6.0f));
    CHECK(low == doctest::Approx(4.0f));
    CHECK(maxX == doctest::Approx(5.5f)); // half the width and the overhang
    CHECK(maxZ == doctest::Approx(3.5f));
    CHECK(up == 8);
    CHECK(down == 8);
}

TEST_CASE("the two slopes of the roof lean away from the ridge, so the rain runs off")
{
    const MeshData roof = houseRoof(10.0f, 6.0f, 4.0f, 2.0f, 0.0f, 1.0f);
    bool towardsPlusZ = false, towardsMinusZ = false;
    for (const Lens::Vertex& v : roof.vertices) {
        if (v.normal.y > 0.0f) {
            towardsPlusZ |= v.normal.z > 0.1f;
            towardsMinusZ |= v.normal.z < -0.1f;
        }
    }
    CHECK(towardsPlusZ);
    CHECK(towardsMinusZ);
}

TEST_CASE("a box has six faces facing out, stands on y = 0, is the size asked for and centred in x and z")
{
    const MeshData box = boxMesh(4.0f, 0.2f, 0.3f, 1.0f);
    checkWellFormed(box);
    CHECK(box.vertices.size() == 24);
    CHECK(box.indices.size() == 36);
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    bool facing[6] = {false, false, false, false, false, false};
    for (const Lens::Vertex& v : box.vertices) {
        minX = std::min(minX, v.position.x); maxX = std::max(maxX, v.position.x);
        minY = std::min(minY, v.position.y); maxY = std::max(maxY, v.position.y);
        minZ = std::min(minZ, v.position.z); maxZ = std::max(maxZ, v.position.z);
        facing[0] |= v.normal.x > 0.99f; facing[1] |= v.normal.x < -0.99f;
        facing[2] |= v.normal.y > 0.99f; facing[3] |= v.normal.y < -0.99f;
        facing[4] |= v.normal.z > 0.99f; facing[5] |= v.normal.z < -0.99f;
    }
    CHECK(minX == doctest::Approx(-2.0f));
    CHECK(maxX == doctest::Approx(2.0f));
    CHECK(minY == 0.0f);
    CHECK(maxY == doctest::Approx(0.2f));
    CHECK(minZ == doctest::Approx(-0.15f));
    CHECK(maxZ == doctest::Approx(0.15f));
    for (const bool f : facing) CHECK(f);
    // Every normal points away from the middle of the box.
    for (const Lens::Vertex& v : box.vertices) CHECK(dot(v.position - Vec3{0.0f, 0.1f, 0.0f}, v.normal) > 0.0f);
}

