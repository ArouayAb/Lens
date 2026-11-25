#pragma once

#include <string>
#include "Rules.hpp"

namespace Collector {

    // The one line of status text for the window title. (The engine has no text rendering yet, so the title is the
    // game's "HUD".) Pure function of the rules, so it can be tested.
    [[nodiscard]] std::string formatStatus(const Rules& rules);

} // Collector
