#pragma once

#include <optional>
#include <string_view>
#include <vector>

namespace Zoom {

    // How much the inspector does while a tool is connected, from the cheapest up: **Armed** (connected, answering requests, nothing else), **Watch** (cheap topics and the frame thumbnail) and **Deep** (per-object
    // records for a short window). The fourth step, **Off**, is a build without the inspector (the release preset), so it is not a mode a client can choose. Each mode has a cost class, not a promised number of
    // milliseconds: Armed does the same work whatever the scene, Watch does not grow with the scene, Deep costs what was asked for. The overhead of each is measured, never promised in advance.
    enum class InspectMode { Armed, Watch, Deep };

    [[nodiscard]] const char* inspectModeName(InspectMode mode) noexcept;
    [[nodiscard]] std::optional<InspectMode> inspectModeFromName(std::string_view name) noexcept;

    // Every mode, the cheapest first: the one table the schemas, the descriptions and the capabilities are made from.
    [[nodiscard]] const std::vector<InspectMode>& allInspectModes() noexcept;

} // Zoom
