#pragma once

#include <cstddef>
#include <lens/core/Math.hpp>
#include <vector>
#include "Options.hpp"

namespace Bench {

    // Where the cargo of the Avalanche stands: crates in blocks (columns by rows by layers, touching), the blocks in a grid with aisles between them. Pure arithmetic, so it is tested without an engine.
    struct Crate {
        Lens::Vec3 centre;
        int block;
        int layer; // 0 on the ground
        int column;
        int row;
    };

    struct StackSpec {
        int columns{12};
        int rows{10};
        int layers{8};
        float size{1.4f}; // the side of a crate, in metres
        float aisle{5.0f}; // the gap between two blocks
    };

    struct YardPlan {
        std::vector<Crate> crates;
        size_t blocks{0};
    };

    // How many bodies the cargo is, for a preset: the physics scene's load (the engine holds 50,000 at most, and the scene needs room for balls and workers).
    [[nodiscard]] size_t cargoBudget(Preset preset);

    // The crates of one block: its base's middle is at `origin` (x, ground height, z).
    [[nodiscard]] std::vector<Crate> stackBlock(const Lens::Vec3& origin, const StackSpec& spec, int blockIndex);

    // Blocks in a grid over the rectangle from (x0, z0) to (x1, z1), row by row, as many as it takes for `target` crates (a whole number of blocks, never more than fit). `ground` is the height they stand on.
    [[nodiscard]] YardPlan planYard(size_t target, float x0, float z0, float x1, float z1, float ground, const StackSpec& spec);

} // Bench
