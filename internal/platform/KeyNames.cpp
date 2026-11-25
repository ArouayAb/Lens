#include "platform/KeyNames.hpp"
#include "util/Log.hpp"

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
        };

        std::string lower(std::string_view text)
        {
            LENS_LOG_BEGIN(debug, "lower", text);
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            { LENS_LOG_END(debug, "lower", result); return result; }
        }

    } // namespace

    std::string keyName(Key key)
    {
        LENS_LOG_BEGIN(trace, "keyName", key);
        LENS_RETURN(trace, "keyName", key == Key::Count ? "none" : names[static_cast<size_t>(key)]);
    }

    Key keyFromName(std::string_view name)
    {
        LENS_LOG_BEGIN(debug, "keyFromName", name);
        const std::string wanted = lower(name);
        for (size_t i = 0; i < names.size(); ++i) {
            if (lower(names[i]) == wanted) {
                LENS_RETURN(debug, "keyFromName", static_cast<Key>(i));
            }
        }
        { LENS_LOG_END(debug, "keyFromName", Key::Count); return Key::Count; }
    }

} // Lens::Internal
