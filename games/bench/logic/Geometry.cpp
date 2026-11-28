#include "Geometry.hpp"

#include <cmath>

namespace Bench {

    namespace {

        using Lens::MeshData;
        using Lens::Vec2;
        using Lens::Vec3;
        using Lens::Vertex;

        // A flat polygon (a triangle or a quad, counter-clockwise from outside) whose texture runs along its first edge and along the way across it, `tileMeters` to a repeat.
        void addFace(MeshData& mesh, const Vec3* points, size_t count, float tileMeters)
        {
            const Vec3 normal = normalize(cross(points[1] - points[0], points[2] - points[0]));
            const Vec3 along = normalize(points[1] - points[0]);
            const Vec3 across = cross(normal, along); // up the face for a wall that faces the viewer, with the texture upright
            const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
            for (size_t i = 0; i < count; ++i) {
                const Vec3 p = points[i] - points[0];
                mesh.vertices.push_back({points[i], normal, Vec2{dot(p, along) / tileMeters, -dot(p, across) / tileMeters}, {}});
            }
            for (uint32_t i = 1; i + 1 < count; ++i) {
                mesh.indices.push_back(first);
                mesh.indices.push_back(first + i);
                mesh.indices.push_back(first + i + 1);
            }
        }

        void quad(MeshData& mesh, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, float tile)
        {
            const Vec3 points[4] = {a, b, c, d};
            addFace(mesh, points, 4, tile);
        }

    } // namespace

    Lens::MeshData tiledPlane(float width, float depth, float tileMeters)
    {
        MeshData mesh;
        const float x = width * 0.5f;
        const float z = depth * 0.5f;
        // Seen from above (+y) with +x to the right and -z away: counter-clockwise from outside is front-left, front-right, back-right, back-left.
        quad(mesh, {-x, 0.0f, z}, {x, 0.0f, z}, {x, 0.0f, -z}, {-x, 0.0f, -z}, tileMeters);
        return mesh;
    }

    Lens::MeshData wallQuad(float width, float height, float tileMeters)
    {
        MeshData mesh;
        const float x = width * 0.5f;
        quad(mesh, {-x, 0.0f, 0.0f}, {x, 0.0f, 0.0f}, {x, height, 0.0f}, {-x, height, 0.0f}, tileMeters);
        return mesh;
    }

    Lens::MeshData boxMesh(float width, float height, float depth, float tileMeters)
    {
        MeshData mesh;
        const float x = width * 0.5f, z = depth * 0.5f, h = height;
        quad(mesh, {-x, 0.0f, z}, {x, 0.0f, z}, {x, h, z}, {-x, h, z}, tileMeters);      // +z
        quad(mesh, {x, 0.0f, -z}, {-x, 0.0f, -z}, {-x, h, -z}, {x, h, -z}, tileMeters);  // -z
        quad(mesh, {x, 0.0f, z}, {x, 0.0f, -z}, {x, h, -z}, {x, h, z}, tileMeters);      // +x
        quad(mesh, {-x, 0.0f, -z}, {-x, 0.0f, z}, {-x, h, z}, {-x, h, -z}, tileMeters);  // -x
        quad(mesh, {-x, h, z}, {x, h, z}, {x, h, -z}, {-x, h, -z}, tileMeters);          // top
        quad(mesh, {-x, 0.0f, -z}, {x, 0.0f, -z}, {x, 0.0f, z}, {-x, 0.0f, z}, tileMeters); // bottom
        return mesh;
    }

    Lens::MeshData houseWalls(float width, float depth, float wallHeight, float ridgeRise, float tileMeters)
    {
        MeshData mesh;
        const float x = width * 0.5f;
        const float z = depth * 0.5f;
        const float h = wallHeight;
        const float top = h + ridgeRise;
        quad(mesh, {-x, 0.0f, z}, {x, 0.0f, z}, {x, h, z}, {-x, h, z}, tileMeters);     // front, +z
        quad(mesh, {x, 0.0f, -z}, {-x, 0.0f, -z}, {-x, h, -z}, {x, h, -z}, tileMeters); // back, -z
        // The ends (the gables): a wall with a point on top, up to the ridge, which runs along x over the middle of the house.
        const Vec3 east[5] = {{x, 0.0f, z}, {x, 0.0f, -z}, {x, h, -z}, {x, top, 0.0f}, {x, h, z}};
        addFace(mesh, east, 5, tileMeters);
        const Vec3 west[5] = {{-x, 0.0f, -z}, {-x, 0.0f, z}, {-x, h, z}, {-x, top, 0.0f}, {-x, h, -z}};
        addFace(mesh, west, 5, tileMeters);
        return mesh;
    }

    Lens::MeshData houseRoof(float width, float depth, float wallHeight, float ridgeRise, float overhang, float tileMeters)
    {
        MeshData mesh;
        const float x = width * 0.5f + overhang;
        const float z = depth * 0.5f + overhang;
        const float h = wallHeight;
        const float top = h + ridgeRise;
        // Two slopes meeting at the ridge (z = 0, along x), each running out past the walls. Seen from outside, and again from below (the same quads the other way round).
        quad(mesh, {-x, h, z}, {x, h, z}, {x, top, 0.0f}, {-x, top, 0.0f}, tileMeters);   // the +z slope
        quad(mesh, {x, h, -z}, {-x, h, -z}, {-x, top, 0.0f}, {x, top, 0.0f}, tileMeters); // the -z slope
        quad(mesh, {-x, top, 0.0f}, {x, top, 0.0f}, {x, h, z}, {-x, h, z}, tileMeters);   // undersides
        quad(mesh, {x, top, 0.0f}, {-x, top, 0.0f}, {-x, h, -z}, {x, h, -z}, tileMeters);
        return mesh;
    }

} // Bench
