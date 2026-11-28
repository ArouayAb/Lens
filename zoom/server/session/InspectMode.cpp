#include "zoom/server/session/InspectMode.hpp"

namespace Zoom {

    const char* inspectModeName(InspectMode mode) noexcept
    {
        switch (mode) {
            case InspectMode::Armed: return "Armed";
            case InspectMode::Watch: return "Watch";
            case InspectMode::Deep: return "Deep";
        }
        return "Armed";
    }

    std::optional<InspectMode> inspectModeFromName(std::string_view name) noexcept
    {
        for (const InspectMode mode : allInspectModes()) {
            if (name == inspectModeName(mode)) return mode;
        }
        return std::nullopt;
    }

    const std::vector<InspectMode>& allInspectModes() noexcept
    {
        static const std::vector<InspectMode> all = {InspectMode::Armed, InspectMode::Watch, InspectMode::Deep};
        return all;
    }

} // Zoom
