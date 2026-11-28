#pragma once

#include <string>
#include <vector>

namespace Bench {

    // The size of a downloaded model, in the units of its file (they are metres, millimetres, feet: it differs from model to model). From tools/measure_bench_models.py.
    struct ModelBox {
        float minX, minY, minZ, maxX, maxY, maxZ;
        [[nodiscard]] float width() const { return maxX - minX; }   // along x
        [[nodiscard]] float height() const { return maxY - minY; }
        [[nodiscard]] float depth() const { return maxZ - minZ; }   // along z
        [[nodiscard]] float centreX() const { return (minX + maxX) * 0.5f; }
        [[nodiscard]] float centreZ() const { return (minZ + maxZ) * 0.5f; }
        [[nodiscard]] float longestSide() const;                    // of width and depth: how long it lies on the ground
    };

    // The box of a model by its folder name ("modular_fort_01", "harbor_crane"), or null if it was not measured.
    [[nodiscard]] const ModelBox* findModelBox(const std::string& name);

    // The box of one part of a pack (a model that is many things in one file: bins, benches, signs), by the pack's folder name and the name of the part, in the units of its mesh. Null if not measured.
    [[nodiscard]] const ModelBox* findPartBox(const std::string& pack, const std::string& part);

    // The names of the parts of a pack that were measured, in the order of the file.
    [[nodiscard]] std::vector<std::string> partNames(const std::string& pack);

    // How many models the table has.
    [[nodiscard]] size_t modelBoxCount();

} // Bench
