#pragma once

#include <string>
#include <vector>

namespace Lens::Internal {

    // One entry of the list of controls the developer tools show: the keys and what they do.
    struct ControlHintEntry {
        std::string keys;
        std::string description;
    };

    // "[W A S D] move". One entry as it is written in the title and the overlay.
    [[nodiscard]] std::string formatControl(const ControlHintEntry& entry);

    // What the engine adds after the window title: "  |  [F3] overlay  [3] vsync  [4] window mode". Empty without entries.
    [[nodiscard]] std::string controlsTitleSuffix(const std::vector<ControlHintEntry>& entries);

    // The entries as lines of text no longer than `maxCharacters` (entries are never split), for the overlay panel.
    [[nodiscard]] std::vector<std::string> controlsLines(const std::vector<ControlHintEntry>& entries, size_t maxCharacters);

} // Lens::Internal
