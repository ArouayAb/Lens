#pragma once

#include <cstdint>

namespace Lens::Internal {

    // Notices when the GPU memory of the game gets close to what the driver gives it, so that it can be said once, not every time it is looked at. It warns when the used memory passes 90% of the budget,
    // and is ready to warn again only after the use has fallen under 80% (so a level that hovers around the line is not a flood of lines).
    class MemoryBudgetWatch {
    public:
        static constexpr double warnAbove = 0.90;
        static constexpr double rearmBelow = 0.80;

        // Returns true when a warning is due now. A budget of 0 (not known) never warns.
        [[nodiscard]] bool update(uint64_t used, uint64_t budget) noexcept;

    private:
        bool warned_{false};
    };

} // Lens::Internal
