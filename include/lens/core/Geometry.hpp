#pragma once

#include <lens/core/Math.hpp>
#include <cstdint>
#include <vector>

namespace Lens {

    // One corner of a triangle. This is the vertex format every mesh in Lens uses.
    struct Vertex {
        Vec3 position;
        Vec3 normal; // direction the surface faces, used for lighting
        Vec2 uv;     // position inside the texture, 0..1 on both axes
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
