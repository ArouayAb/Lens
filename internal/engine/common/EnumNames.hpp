#pragma once

#include <lens/scene/Components.hpp>
#include <lens/app/Engine.hpp>
#include <lens/app/Settings.hpp>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace Lens::Internal {

    // The names of the values of an enumeration as they are written in settings files, project files and on the command line ("low-latency",
    // "borderless"). One table per enumeration, here, is the only place that says which value has which name: reading, writing and the error
    // messages that list the choices all use it. (What the game shows to the player is its own business: "ACES", "LOW LATENCY".)
    template<typename Enum>
    struct EnumName {
        Enum value;
        const char* name;
    };

    // Specialised below for every enumeration with names: `table` has every value, in the order of the enumeration; `fallback` is what a number that is
    // not a value of the enumeration (a cast gone wrong, a corrupt struct) is called.
    template<typename Enum>
    struct EnumNames;

    template<>
    struct EnumNames<VsyncMode> {
        static constexpr std::array<EnumName<VsyncMode>, 3> table{{
            {VsyncMode::Off, "off"}, {VsyncMode::On, "on"}, {VsyncMode::LowLatency, "low-latency"}}};
        static constexpr VsyncMode fallback = VsyncMode::On;
    };

    template<>
    struct EnumNames<WindowMode> {
        static constexpr std::array<EnumName<WindowMode>, 3> table{{
            {WindowMode::Windowed, "windowed"}, {WindowMode::Borderless, "borderless"}, {WindowMode::Fullscreen, "fullscreen"}}};
        static constexpr WindowMode fallback = WindowMode::Windowed;
    };

    template<>
    struct EnumNames<ToneMapper> {
        static constexpr std::array<EnumName<ToneMapper>, 4> table{{
            {ToneMapper::Aces, "aces"}, {ToneMapper::Reinhard, "reinhard"}, {ToneMapper::Neutral, "neutral"}, {ToneMapper::Linear, "linear"}}};
        static constexpr ToneMapper fallback = ToneMapper::Aces;
    };

    template<>
    struct EnumNames<ShadowQuality> {
        static constexpr std::array<EnumName<ShadowQuality>, 4> table{{
            {ShadowQuality::Off, "off"}, {ShadowQuality::Low, "low"}, {ShadowQuality::Medium, "medium"}, {ShadowQuality::High, "high"}}};
        static constexpr ShadowQuality fallback = ShadowQuality::Medium;
    };

    template<>
    struct EnumNames<Backend> {
        static constexpr std::array<EnumName<Backend>, 3> table{{{Backend::Auto, "auto"}, {Backend::Vulkan, "vulkan"}, {Backend::Null, "null"}}};
        static constexpr Backend fallback = Backend::Auto;
    };

    template<>
    struct EnumNames<ColliderShape> {
        static constexpr std::array<EnumName<ColliderShape>, 3> table{{{ColliderShape::Box, "box"}, {ColliderShape::Sphere, "sphere"}, {ColliderShape::Capsule, "capsule"}}};
        static constexpr ColliderShape fallback = ColliderShape::Box;
    };

    template<>
    struct EnumNames<BodyType> {
        static constexpr std::array<EnumName<BodyType>, 3> table{{{BodyType::Static, "static"}, {BodyType::Dynamic, "dynamic"}, {BodyType::Kinematic, "kinematic"}}};
        static constexpr BodyType fallback = BodyType::Dynamic;
    };

    template<>
    struct EnumNames<AudioBus> {
        static constexpr std::array<EnumName<AudioBus>, 2> table{{{AudioBus::Effects, "effects"}, {AudioBus::Music, "music"}}};
        static constexpr AudioBus fallback = AudioBus::Effects;
    };

    template<>
    struct EnumNames<ParticleBlend> {
        static constexpr std::array<EnumName<ParticleBlend>, 2> table{{{ParticleBlend::Additive, "additive"}, {ParticleBlend::Alpha, "alpha"}}};
        static constexpr ParticleBlend fallback = ParticleBlend::Additive;
    };

    // A table that misses a value (or an enumeration that grew without it) is a compile error.
    static_assert(EnumNames<VsyncMode>::table.size() == detail::vsyncModeCount);
    static_assert(EnumNames<WindowMode>::table.size() == detail::windowModeCount);
    static_assert(EnumNames<ToneMapper>::table.size() == detail::toneMapperCount);
    static_assert(EnumNames<ShadowQuality>::table.size() == detail::shadowQualityCount);

    // The name of a value ("low-latency").
    template<typename Enum>
    [[nodiscard]] constexpr const char* nameOf(Enum value)
    {
        for (const EnumName<Enum>& entry : EnumNames<Enum>::table) {
            if (entry.value == value) return entry.name;
        }
        return nameOf(EnumNames<Enum>::fallback);
    }

    // Whether a number is one of the values of the enumeration (a cast from a number can make any).
    template<typename Enum>
    [[nodiscard]] constexpr bool isKnown(Enum value)
    {
        for (const EnumName<Enum>& entry : EnumNames<Enum>::table) {
            if (entry.value == value) return true;
        }
        return false;
    }

    // The value of a name, or nothing if there is no such name.
    template<typename Enum>
    [[nodiscard]] constexpr std::optional<Enum> valueOf(std::string_view name)
    {
        for (const EnumName<Enum>& entry : EnumNames<Enum>::table) {
            if (name == entry.name) return entry.value;
        }
        return std::nullopt;
    }

    // The choices for an error message: `auto, vulkan or null`, or with `quote` `"auto", "vulkan" or "null"`.
    template<typename Enum>
    [[nodiscard]] std::string choicesOf(bool quote = false)
    {
        const auto& table = EnumNames<Enum>::table;
        std::string result;
        for (size_t i = 0; i < table.size(); ++i) {
            if (i > 0) result += i + 1 == table.size() ? " or " : ", ";
            result += quote ? std::string("\"") + table[i].name + "\"" : std::string(table[i].name);
        }
        return result;
    }

} // Lens::Internal
