#pragma once

#include <lens/core/Geometry.hpp>

namespace Lens::Internal {

    // True if at least one vertex has a tangent.
    [[nodiscard]] bool hasTangents(const MeshData& mesh);

    // Works out the tangent of every vertex from the positions and uvs of the triangles around it (the direction in which u grows, made
    // perpendicular to the normal; w says whether the texture is mirrored). Meshes that already have tangents are left alone.
    // Normal maps cannot work without them.
    void generateTangents(MeshData& mesh);

} // Lens::Internal
