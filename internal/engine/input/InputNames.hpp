#pragma once

#include <lens/input/Actions.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace Lens::Internal {

    // What a source of input is called. Two spellings: one for people (a menu: "Space", "Pad A", "Left Stick Right") and one for files (the settings file:
    // "key:Space", "pad:A", "padaxis:LeftX+"), which can be read back.

    // For people.
    [[nodiscard]] std::string describeSource(const InputSource& source);

    // For files: `kind:Name`, and for an axis action a direction after the name: `+` or `-` (a scale of 1 or -1), or `*2.5` for any other. A button's bindings
    // have no direction. A source of type None is "none".
    [[nodiscard]] std::string sourceToText(const InputSource& source, ActionKind kind);

    // The source a file's text names, or nothing if it is not one (an unknown kind or name, a direction that is not a number, text after the end). Does not
    // need to know the kind of the action: a direction is read when it is there.
    [[nodiscard]] std::optional<InputSource> sourceFromText(std::string_view text);

} // Lens::Internal
