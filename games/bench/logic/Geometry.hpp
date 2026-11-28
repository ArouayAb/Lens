#pragma once

#include <lens/core/Geometry.hpp>

namespace Bench {

    // The simple shapes the town is built from, with texture coordinates in the size of the world: one repeat of a texture is `tileMeters` long, so a material looks the same size on a wall of
    // 3 metres and on one of 30. Triangles are counter-clockwise seen from outside, normals have length 1, +Y is up. The engine works out the tangents.

    // A flat rectangle facing up, centred on the origin, `width` along x and `depth` along z.
    [[nodiscard]] Lens::MeshData tiledPlane(float width, float depth, float tileMeters);

    // A vertical rectangle facing +z, centred in x, from y = 0 up to `height`.
    [[nodiscard]] Lens::MeshData wallQuad(float width, float height, float tileMeters);

    // A box: `width` along x, `height` up from y = 0 and `depth` along z, centred in x and z, six faces facing out, the texture `tileMeters` to a repeat on every face (a curb, a step, a kerbstone).
    [[nodiscard]] Lens::MeshData boxMesh(float width, float height, float depth, float tileMeters);

    // The four walls of a house: a box `width` (x) by `depth` (z) and `wallHeight` high, with the two ends (the gables, facing +x and -x) carried up to a ridge `ridgeRise` above the top of the walls,
    // along z. Centred on the origin, from y = 0. No floor and no roof.
    [[nodiscard]] Lens::MeshData houseWalls(float width, float depth, float wallHeight, float ridgeRise, float tileMeters);

    // The two slopes of the roof of that house, which overhang the walls by `overhang` on every side and are as thick as nothing (they are seen from outside and from below). Sits on the walls.
    [[nodiscard]] Lens::MeshData houseRoof(float width, float depth, float wallHeight, float ridgeRise, float overhang, float tileMeters);

} // Bench
