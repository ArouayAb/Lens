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
    // A coarser version of a mesh: another list of triangles over the same vertices (fewer, bigger triangles that use some of the vertices), for when the mesh is far away. `error` is how far the
    // coarser surface can be from the full one, as a share of the mesh's size (its bounding radius): 0.01 means a hundredth of the radius. A mesh far enough that this is under a pixel is drawn with
    // it. See Assets::createMesh and the graphics.lodPixelError setting.
    struct MeshLod {
        std::vector<uint32_t> indices;
        float error{0.0f};
    };

    struct MeshData {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
        // Coarser versions, from the finest to the coarsest: each has fewer triangles and a bigger error than the one before it (and than the full mesh, which has an error of 0). Empty: one level.
        std::vector<MeshLod> lods{};
    };

    // The same, as the pointers the library's interface takes.
    struct MeshLodView {
        const uint32_t* indices{nullptr};
        size_t indexCount{0};
        float error{0.0f};
    };

    // A pixel image in CPU memory, 4 bytes per pixel (red, green, blue, alpha).
    struct ImageData {
        uint32_t width{0};
        uint32_t height{0};
        std::vector<uint8_t> pixels;
    };

} // Lens
