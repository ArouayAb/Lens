#pragma once

#include <lens/core/Math.hpp>
#include <lens/core/Vec4.hpp>
#include <cstdint>
#include <vector>

namespace Lens {

    // One corner of a triangle. This is the vertex format every mesh in Lens uses.
    struct Vertex {
        Vec3 position;
        Vec3 normal; // direction the surface faces, used for lighting
        Vec2 uv;     // position inside the texture, 0..1 on both axes
        // The direction "to the right" of the texture on the surface (xyz), and which way the texture is mirrored (w, +1 or -1). Normal maps
        // need it. Leave it zero and the engine works it out from the positions and uvs when the mesh is created.
        Vec4 tangent{};
    };

    // A mesh in CPU memory: corners plus a list of triangles that index into them.
    // Three consecutive indices form one triangle, listed counter-clockwise when seen from outside.
    struct MeshData {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    // A pixel image in CPU memory, 4 bytes per pixel (red, green, blue, alpha).
    struct ImageData {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> pixels;
    };

} // Lens
