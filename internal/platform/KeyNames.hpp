#pragma once

#include <lens/input/Input.hpp>
#include <string>
#include <string_view>

namespace Lens::Internal {

    // The name of a key as it is written in files ("F3", "Space", "LeftShift"). Key::Count is "none".
    [[nodiscard]] std::string keyName(Key key);

    // The key with this name (any capitalisation), or Key::Count if there is none. "none" gives Key::Count too, so
    // callers that care about the difference check the text first.
    [[nodiscard]] Key keyFromName(std::string_view name);

} // Lens::Internal
