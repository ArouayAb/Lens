#pragma once

#include <cstdint>
#include <filesystem>
#include <lens/core/Geometry.hpp>
#include <span>
#include <vector>

namespace Lens::Internal {

    // The levels of detail of the meshes of a glTF file, made ahead of time by `lens_meshlod` and kept in a file beside it (`castle.gltf` has `castle.lods`): the engine reads it with the model and gives
    // every mesh its levels. The meshes are the ones `prepareGltf` makes, in its order; each entry remembers the size of the mesh it was made for, so that a file that was changed after the levels were
    // made is noticed (and the levels are left out, with a warning) instead of drawing wrong triangles.
    struct MeshLodSet {
        uint32_t vertexCount{0};
        uint32_t indexCount{0};      // of the full mesh
        std::vector<MeshLod> lods;   // coarser levels, finest first (see MeshData::lods)
    };

    [[nodiscard]] std::filesystem::path meshLodPath(const std::filesystem::path& model);

    // The file's bytes, and the sets from them. Throws std::runtime_error saying what is wrong (not this kind of file, cut short, an index past the vertices of its mesh, levels that do not get coarser).
    [[nodiscard]] std::vector<uint8_t> writeMeshLods(const std::vector<MeshLodSet>& sets);
    [[nodiscard]] std::vector<MeshLodSet> parseMeshLods(std::span<const uint8_t> bytes);
    [[nodiscard]] std::vector<MeshLodSet> loadMeshLods(const std::filesystem::path& path);

    // Gives the meshes their levels from the file next to `model`, if there is one and it fits them. Returns how many meshes got levels; a file that does not fit is left alone with a warning.
    size_t attachMeshLods(std::vector<MeshData>& meshes, const std::filesystem::path& model);

} // Lens::Internal
