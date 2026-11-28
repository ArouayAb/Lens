#include "StackPlan.hpp"

#include <algorithm>
#include <cmath>

namespace Bench {

    size_t cargoBudget(Preset preset)
    {
        switch (preset) {
            case Preset::Low: return 600;
            case Preset::Medium: return 1500;
            case Preset::High: return 3000;
            case Preset::Ultra: return 6000;
        }
        return 600;
    }

    std::vector<Crate> stackBlock(const Lens::Vec3& origin, const StackSpec& spec, int blockIndex)
    {
        std::vector<Crate> crates;
        if (spec.columns <= 0 || spec.rows <= 0 || spec.layers <= 0 || spec.size <= 0.0f) return crates;
        crates.reserve(static_cast<size_t>(spec.columns) * static_cast<size_t>(spec.rows) * static_cast<size_t>(spec.layers));
        const float width = static_cast<float>(spec.columns) * spec.size;
        const float depth = static_cast<float>(spec.rows) * spec.size;
        for (int layer = 0; layer < spec.layers; ++layer) {
            for (int row = 0; row < spec.rows; ++row) {
                for (int column = 0; column < spec.columns; ++column) {
                    const Lens::Vec3 centre{origin.x - width * 0.5f + (static_cast<float>(column) + 0.5f) * spec.size, origin.y + (static_cast<float>(layer) + 0.5f) * spec.size,
                                            origin.z - depth * 0.5f + (static_cast<float>(row) + 0.5f) * spec.size};
                    crates.push_back({centre, blockIndex, layer, column, row});
                }
            }
        }
        return crates;
    }

    YardPlan planYard(size_t target, float x0, float z0, float x1, float z1, float ground, const StackSpec& spec)
    {
        YardPlan plan;
        const size_t perBlock = static_cast<size_t>(std::max(spec.columns, 0)) * static_cast<size_t>(std::max(spec.rows, 0)) * static_cast<size_t>(std::max(spec.layers, 0));
        if (perBlock == 0 || target == 0 || spec.size <= 0.0f) return plan;
        const float stepX = static_cast<float>(spec.columns) * spec.size + spec.aisle;
        const float stepZ = static_cast<float>(spec.rows) * spec.size + spec.aisle;
        const int across = static_cast<int>(std::floor((std::abs(x1 - x0) + spec.aisle) / stepX));
        const int down = static_cast<int>(std::floor((std::abs(z1 - z0) + spec.aisle) / stepZ));
        const size_t wanted = (target + perBlock - 1) / perBlock;
        const size_t room = static_cast<size_t>(std::max(across, 0)) * static_cast<size_t>(std::max(down, 0));
        const size_t blocks = std::min(wanted, room);
        const float left = std::min(x0, x1);
        const float far = std::min(z0, z1);
        for (size_t b = 0; b < blocks; ++b) {
            const int column = static_cast<int>(b % static_cast<size_t>(across));
            const int line = static_cast<int>(b / static_cast<size_t>(across));
            const Lens::Vec3 origin{left + (static_cast<float>(column) + 0.5f) * stepX - spec.aisle * 0.5f, ground, far + (static_cast<float>(line) + 0.5f) * stepZ - spec.aisle * 0.5f};
            std::vector<Crate> block = stackBlock(origin, spec, static_cast<int>(b));
            plan.crates.insert(plan.crates.end(), block.begin(), block.end());
        }
        plan.blocks = blocks;
        return plan;
    }

} // Bench
