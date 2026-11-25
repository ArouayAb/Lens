#pragma once

#include <array>
#include <cstdint>
#include <lens/core/Geometry.hpp>

// Ready-made shapes and images. Header-only, so they are compiled in your own program.

namespace Lens {

    // A cube centred on the origin; every face has its own four vertices so each face has a flat normal.
    [[nodiscard]] inline MeshData makeCube(float size = 1.0f)
    {
        const float h = size * 0.5f;

        // Each face: a normal and two edge directions (u to the right, v up) as seen from outside.
        struct Face {
            Vec3 normal;
            Vec3 u;
            Vec3 v;
        };
        const std::array<Face, 6> faces{{
            {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},   // front  (+Z)
            {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}, // back   (-Z)
            {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  // right  (+X)
            {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},  // left   (-X)
            {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},  // top    (+Y)
            {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},  // bottom (-Y)
        }};

        MeshData mesh;
        for (const Face& face : faces) {
            const auto base = static_cast<uint32_t>(mesh.vertices.size());
            const Vec3 centre = face.normal * h;
            // Corners in counter-clockwise order seen from outside: bottom-left, bottom-right, top-right, top-left.
            mesh.vertices.push_back({centre - face.u * h - face.v * h, face.normal, {0.0f, 1.0f}});
            mesh.vertices.push_back({centre + face.u * h - face.v * h, face.normal, {1.0f, 1.0f}});
            mesh.vertices.push_back({centre + face.u * h + face.v * h, face.normal, {1.0f, 0.0f}});
            mesh.vertices.push_back({centre - face.u * h + face.v * h, face.normal, {0.0f, 0.0f}});
            for (uint32_t index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                mesh.indices.push_back(base + index);
            }
        }
        return mesh;
    }

    // A two colour checkerboard with a marked corner, handy to see how a texture is mapped.
    [[nodiscard]] inline ImageData makeCheckerboard(uint32_t size = 256, uint32_t cells = 8)
    {
        ImageData image{size, size, std::vector<uint8_t>(static_cast<size_t>(size) * size * 4)};
        const uint32_t cellSize = size / cells;

        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const uint32_t cellX = x / cellSize;
                const uint32_t cellY = y / cellSize;
                const bool light = ((cellX + cellY) % 2) == 0;

                std::array<uint8_t, 3> colour = light ? std::array<uint8_t, 3>{240, 170, 60}
                                                      : std::array<uint8_t, 3>{40, 60, 120};
                if (cellX == 0 && cellY == 0) {
                    colour = {220, 40, 40}; // the top-left cell is red, so the orientation is visible
                }

                const size_t offset = (static_cast<size_t>(y) * size + x) * 4;
                image.pixels[offset + 0] = colour[0];
                image.pixels[offset + 1] = colour[1];
                image.pixels[offset + 2] = colour[2];
                image.pixels[offset + 3] = 255;
            }
        }
        return image;
    }

} // Lens
