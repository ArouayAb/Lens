#pragma once

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace Lens {

    // One corner of a triangle. This is the vertex format every mesh in Lens uses.
    struct Vertex {
        glm::vec3 position;
        glm::vec3 normal; // direction the surface faces, used for lighting
        glm::vec2 uv;     // position inside the texture, 0..1 on both axes
    };

    // A mesh in CPU memory: corners plus a list of triangles that index into them.
    // Three consecutive indices form one triangle, listed counter-clockwise when seen from outside.
    struct MeshData {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    // A cube centred on the origin; every face has its own four vertices so each face has a flat normal.
    [[nodiscard]] MeshData makeCube(float size = 1.0f);

    // A pixel image in CPU memory, 4 bytes per pixel (red, green, blue, alpha).
    struct ImageData {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> pixels;
    };

    // A two colour checkerboard with a marked corner, handy to see how a texture is mapped.
    [[nodiscard]] ImageData makeCheckerboard(uint32_t size = 256, uint32_t cells = 8);

} // Lens
