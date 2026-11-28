#include "platform/input/KeyNames.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace Lens::Internal {

    namespace {

        // In the order of the Key enum.
        constexpr std::array<const char*, static_cast<size_t>(Key::Count)> names{
            "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
            "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
            "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
            "Space", "Enter", "Escape", "Tab", "Backspace", "Delete", "Insert", "Home", "End", "PageUp", "PageDown",
            "Left", "Right", "Up", "Down",
            "LeftShift", "RightShift", "LeftControl", "RightControl", "LeftAlt", "RightAlt",
            "Minus", "Equal", "LeftBracket", "RightBracket", "Backslash", "Semicolon", "Apostrophe", "Comma", "Period", "Slash", "GraveAccent",
            "CapsLock", "ScrollLock", "NumLock", "PrintScreen", "Pause", "Menu", "LeftSuper", "RightSuper",
            "Kp0", "Kp1", "Kp2", "Kp3", "Kp4", "Kp5", "Kp6", "Kp7", "Kp8", "Kp9", "KpDecimal", "KpDivide", "KpMultiply", "KpSubtract", "KpAdd", "KpEnter", "KpEqual",
            "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24",
        };

        std::string lower(std::string_view text)
        {
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

    } // namespace

    std::string keyName(Key key)
    {
        return key == Key::Count ? "none" : names[static_cast<size_t>(key)];
    }

    Key keyFromName(std::string_view name)
    {
        const std::string wanted = lower(name);
        for (size_t i = 0; i < names.size(); ++i) {
            if (lower(names[i]) == wanted) {
                return static_cast<Key>(i);
            }
        }
        return Key::Count;
    }

} // Lens::Internal
