#pragma once

#include <lens/canvas/Canvas.hpp>
#include <string>
#include <vector>
#include "Rules.hpp"

namespace Collector {

    // The one line of status text for the console and for tests. Pure function of the rules.
    [[nodiscard]] std::string formatStatus(const Rules& rules);

    struct HudRect {
        Lens::Rect area;
        Lens::Color color;
    };
    struct HudText {
        Lens::Vec2 position;
        std::string text;
        Lens::TextStyle style;
    };

    // What the player sees on top of the game: a bar with the coins, lives and time, and at the end of a round a dimmed screen with the result. Pure
    // function of the rules and the size of the screen (in screen units), so it can be tested without an engine. The rectangles are drawn first, then
    // the texts.
    struct HudLayout {
        std::vector<HudRect> rects;
        std::vector<HudText> texts;
    };
    [[nodiscard]] HudLayout layoutHud(const Rules& rules, const Lens::Size& screen);

    // A sentence about what a key did, in the corner at the bottom of the screen (empty text: nothing).
    [[nodiscard]] HudText layoutNotice(const std::string& notice, const Lens::Size& screen);

} // Collector
