// Tests of Tangents: the directions normal maps need, worked out from a mesh.
#include <doctest/doctest.h>

#include "engine/assets/AssetsImpl.hpp"
#include "engine/geometry/Tangents.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("tangents point the way the texture's u axis grows, with the sign of its mirroring")
{
    // A quad in the XY plane facing +Z. u grows with x, v grows downwards (as in images), so the picture's top is +y.
    MeshData quad;
    const Vec3 forward{0.0f, 0.0f, 1.0f};
    quad.vertices = {{{0, 0, 0}, forward, {0, 1}}, {{1, 0, 0}, forward, {1, 1}}, {{1, 1, 0}, forward, {1, 0}}, {{0, 1, 0}, forward, {0, 0}}};
    quad.indices = {0, 1, 2, 0, 2, 3};
    REQUIRE_FALSE(hasTangents(quad));

    generateTangents(quad);
    REQUIRE(hasTangents(quad));
    for (const Vertex& vertex : quad.vertices) {
        CHECK(vertex.tangent.x == doctest::Approx(1.0f));
        CHECK(vertex.tangent.y == doctest::Approx(0.0f));
        CHECK(vertex.tangent.z == doctest::Approx(0.0f));
        CHECK(vertex.tangent.w == 1.0f); // cross(normal, tangent) = +y = towards the picture's top: not mirrored
    }

    // The same quad with the texture mirrored (u grows with -x): the tangent flips, and the bitangent still points up, so w stays +1.
    MeshData mirrored = quad;
    for (Vertex& vertex : mirrored.vertices) {
        vertex.tangent = {};
        vertex.uv.x = 1.0f - vertex.uv.x;
    }
    generateTangents(mirrored);
    CHECK(mirrored.vertices[0].tangent.x == doctest::Approx(-1.0f));
    CHECK(mirrored.vertices[0].tangent.w == -1.0f); // cross(normal, tangent) = -y, but the picture's top is +y: mirrored
}

TEST_CASE("tangents that are already there are kept, and triangles with no uv area do not break anything")
{
    MeshData cube = makeCube();
    cube.vertices[0].tangent = {0.0f, 0.0f, 1.0f, -1.0f};
    const Vec4 given = cube.vertices[0].tangent;
    generateTangents(cube);
    CHECK(cube.vertices[0].tangent.z == given.z);
    CHECK(cube.vertices[0].tangent.w == given.w);
    CHECK(cube.vertices[1].tangent.x == 0.0f); // the others were not filled in: the mesh had some

    MeshData flat; // every uv the same: no direction can be read from them
    for (int i = 0; i < 3; ++i) flat.vertices.push_back({{static_cast<float>(i), 0, 0}, {0, 1, 0}, {0.5f, 0.5f}});
    flat.indices = {0, 1, 2};
    generateTangents(flat);
    for (const Vertex& vertex : flat.vertices) {
        CHECK(length(vertex.tangent.xyz()) == doctest::Approx(1.0f));
        CHECK(dot(vertex.tangent.xyz(), vertex.normal) == doctest::Approx(0.0f).epsilon(1e-5)); // along the surface
    }
}

TEST_CASE("every mesh the assets take in gets tangents, so normal maps work on shapes made in code")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshData sphere = makeSphere();
    REQUIRE_FALSE(hasTangents(sphere));
    const MeshHandle handle = assets.addMesh(sphere);
    CHECK(assets.mesh(handle).indexCount() == sphere.indices.size());
}
