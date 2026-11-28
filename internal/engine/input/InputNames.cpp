#include "engine/input/InputNames.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include "platform/input/KeyNames.hpp"

namespace Lens::Internal {

    namespace {

        constexpr std::array<const char*, static_cast<size_t>(MouseButton::Count)> mouseButtonNames{"Left", "Right", "Middle", "Extra1", "Extra2"};
        constexpr std::array<const char*, 3> mouseAxisNames{"MoveX", "MoveY", "Scroll"};
        constexpr std::array<const char*, static_cast<size_t>(GamepadButton::Count)> gamepadButtonNames{
            "A", "B", "X", "Y", "LeftBumper", "RightBumper", "Back", "Start", "Guide", "LeftThumb", "RightThumb", "DpadUp", "DpadDown", "DpadLeft", "DpadRight"};
        constexpr std::array<const char*, static_cast<size_t>(GamepadAxis::Count)> gamepadAxisNames{"LeftX", "LeftY", "RightX", "RightY", "LeftTrigger", "RightTrigger"};

        // For people.
        constexpr std::array<const char*, static_cast<size_t>(GamepadButton::Count)> gamepadButtonLabels{
            "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Guide", "L3", "R3", "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right"};

        std::string lower(std::string_view text)
        {
            std::string result(text);
            std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }

        template<size_t N>
        std::optional<uint16_t> indexOf(const std::array<const char*, N>& names, std::string_view wanted)
        {
            const std::string text = lower(wanted);
            for (size_t i = 0; i < N; ++i) {
                if (lower(names[i]) == text) return static_cast<uint16_t>(i);
            }
            return std::nullopt;
        }

        bool inRange(const InputSource& source)
        {
            switch (source.type) {
                case InputSource::Type::None: return true;
                case InputSource::Type::Key: return source.code < static_cast<uint16_t>(Key::Count);
                case InputSource::Type::MouseButton: return source.code < static_cast<uint16_t>(MouseButton::Count);
                case InputSource::Type::MouseAxis: return source.code < mouseAxisNames.size();
                case InputSource::Type::GamepadButton: return source.code < static_cast<uint16_t>(GamepadButton::Count);
                case InputSource::Type::GamepadAxis: return source.code < static_cast<uint16_t>(GamepadAxis::Count);
            }
            return false;
        }

    } // namespace

    std::string describeSource(const InputSource& source)
    {
        if (!inRange(source)) return "";
        switch (source.type) {
            case InputSource::Type::None: return "";
            case InputSource::Type::Key: return keyName(static_cast<Key>(source.code));
            case InputSource::Type::MouseButton:
                switch (static_cast<MouseButton>(source.code)) {
                    case MouseButton::Left: return "Mouse Left";
                    case MouseButton::Right: return "Mouse Right";
                    case MouseButton::Middle: return "Mouse Middle";
                    case MouseButton::Extra1: return "Mouse 4";
                    case MouseButton::Extra2: return "Mouse 5";
                    case MouseButton::Count: break;
                }
                return "";
            case InputSource::Type::MouseAxis:
                switch (static_cast<MouseAxis>(source.code)) {
                    case MouseAxis::MoveX: return "Mouse X";
                    case MouseAxis::MoveY: return "Mouse Y";
                    case MouseAxis::Scroll: return "Mouse Wheel";
                }
                return "";
            case InputSource::Type::GamepadButton: return std::string("Pad ") + gamepadButtonLabels[source.code];
            case InputSource::Type::GamepadAxis: {
                const bool positive = source.scale >= 0.0f;
                switch (static_cast<GamepadAxis>(source.code)) {
                    case GamepadAxis::LeftX: return positive ? "Pad Left Stick Right" : "Pad Left Stick Left";
                    case GamepadAxis::LeftY: return positive ? "Pad Left Stick Down" : "Pad Left Stick Up"; // y goes down, like the screen
                    case GamepadAxis::RightX: return positive ? "Pad Right Stick Right" : "Pad Right Stick Left";
                    case GamepadAxis::RightY: return positive ? "Pad Right Stick Down" : "Pad Right Stick Up";
                    case GamepadAxis::LeftTrigger: return "Pad Left Trigger";
                    case GamepadAxis::RightTrigger: return "Pad Right Trigger";
                    case GamepadAxis::Count: break;
                }
                return "";
            }
        }
        return "";
    }

    std::string sourceToText(const InputSource& source, ActionKind kind)
    {
        if (source.type == InputSource::Type::None || !inRange(source)) return "none";
        std::string text;
        switch (source.type) {
            case InputSource::Type::Key: text = "key:" + keyName(static_cast<Key>(source.code)); break;
            case InputSource::Type::MouseButton: text = std::string("mouse:") + mouseButtonNames[source.code]; break;
            case InputSource::Type::MouseAxis: text = std::string("mouseaxis:") + mouseAxisNames[source.code]; break;
            case InputSource::Type::GamepadButton: text = std::string("pad:") + gamepadButtonNames[source.code]; break;
            case InputSource::Type::GamepadAxis: text = std::string("padaxis:") + gamepadAxisNames[source.code]; break;
            case InputSource::Type::None: break;
        }
        if (kind == ActionKind::Axis) {
            if (source.scale == 1.0f) text += '+';
            else if (source.scale == -1.0f) text += '-';
            else text += std::format("*{}", source.scale);
        }
        return text;
    }

    std::optional<InputSource> sourceFromText(std::string_view text)
    {
        if (lower(text) == "none") return InputSource{};
        const size_t colon = text.find(':');
        if (colon == std::string_view::npos) return std::nullopt;
        const std::string kind = lower(text.substr(0, colon));
        std::string_view rest = text.substr(colon + 1);

        // The direction, if there is one: `+`, `-` or `*number`, at the end.
        float scale = 1.0f;
        const size_t mark = rest.find_first_of("+-*");
        if (mark != std::string_view::npos) {
            const std::string_view direction = rest.substr(mark);
            if (direction == "+") {
                scale = 1.0f;
            } else if (direction == "-") {
                scale = -1.0f;
            } else if (direction.size() > 1 && direction[0] == '*') {
                const std::string_view number = direction.substr(1);
                float parsed = 0.0f;
                const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), parsed);
                if (error != std::errc{} || end != number.data() + number.size() || !std::isfinite(parsed)) return std::nullopt;
                scale = parsed;
            } else {
                return std::nullopt;
            }
            rest = rest.substr(0, mark);
        }

        if (kind == "key") {
            const Key key = keyFromName(rest);
            if (key == Key::Count) return std::nullopt;
            return InputSource(key, scale);
        }
        if (kind == "mouse") {
            if (const auto index = indexOf(mouseButtonNames, rest)) return InputSource(static_cast<MouseButton>(*index), scale);
            return std::nullopt;
        }
        if (kind == "mouseaxis") {
            if (const auto index = indexOf(mouseAxisNames, rest)) return InputSource(static_cast<MouseAxis>(*index), scale);
            return std::nullopt;
        }
        if (kind == "pad") {
            if (const auto index = indexOf(gamepadButtonNames, rest)) return InputSource(static_cast<GamepadButton>(*index), scale);
            return std::nullopt;
        }
        if (kind == "padaxis") {
            if (const auto index = indexOf(gamepadAxisNames, rest)) return InputSource(static_cast<GamepadAxis>(*index), scale);
            return std::nullopt;
        }
        return std::nullopt;
    }

} // Lens::Internal
