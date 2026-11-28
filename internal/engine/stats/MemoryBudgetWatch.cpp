#include "engine/stats/MemoryBudgetWatch.hpp"

namespace Lens::Internal {

    bool MemoryBudgetWatch::update(uint64_t used, uint64_t budget) noexcept
    {
        if (budget == 0) return false;
        const double share = static_cast<double>(used) / static_cast<double>(budget);
        if (warned_) {
            if (share < rearmBelow) warned_ = false;
            return false;
        }
        if (share > warnAbove) {
            warned_ = true;
            return true;
        }
        return false;
    }

} // Lens::Internal
