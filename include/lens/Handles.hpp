#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>

namespace Lens {

    // An entity is just an id. What it is and does comes from the parts attached to it (see Scene).
    // The id contains a version, so the id of a destroyed entity is detected as invalid instead of
    // silently pointing at a newer entity that reused the slot.
    struct EntityId {
        static constexpr uint32_t invalid = std::numeric_limits<uint32_t>::max();
        uint32_t id{invalid};

        [[nodiscard]] constexpr bool isNull() const noexcept { return id == invalid; }
        friend constexpr bool operator==(const EntityId&, const EntityId&) = default;
    };
    inline constexpr EntityId NullEntityId{};

    // References to things the engine owns. Small, copyable, and safe to store in your own classes. A handle carries a generation: when an asset is released
    // its slot may be used for another one, and the old handle, which has the old generation, no longer finds anything (it is not mistaken for the new
    // asset). `valid()` only says that a handle was set; whether it still refers to something is for the engine to say.
    template<typename Tag>
    struct Handle {
        static constexpr uint32_t invalid = std::numeric_limits<uint32_t>::max();
        uint32_t index{invalid};
        uint32_t generation{0};
        [[nodiscard]] constexpr bool valid() const noexcept { return index != invalid; }
        friend constexpr bool operator==(const Handle&, const Handle&) = default;
    };

    struct MeshTag;
    struct TextureTag;
    struct MaterialTag;
    struct ModelTag;
    struct EnvironmentTag;
    struct LoadTag;
    struct FontTag;
    struct ActionTag;
    struct SoundTag;
    struct VoiceTag;
    using MeshHandle = Handle<MeshTag>;         // a shape: vertices and triangles
    using TextureHandle = Handle<TextureTag>;   // a picture on the GPU that materials can use
    using MaterialHandle = Handle<MaterialTag>; // how a surface looks
    using ModelHandle = Handle<ModelTag>;       // an imported file: several meshes and materials
    using ActionHandle = Handle<ActionTag>;             // something the player can do (jump, move): see Actions
    using FontHandle = Handle<FontTag>;                 // a typeface for text (the default one needs no handle)
    using SoundHandle = Handle<SoundTag>;               // a sound loaded from a file or made from samples: see Assets::loadSound
    using Voice = Handle<VoiceTag>;                     // one sound that is playing now (see Audio); it stops being valid when the sound ends
    using EnvironmentHandle = Handle<EnvironmentTag>; // the sky around a scene: what it lights surfaces with and what they reflect
    using LoadHandle = Handle<LoadTag>;                 // a load that runs in the background: see Assets::loadModelAsync

} // Lens

namespace std {
    template<>
    struct hash<Lens::EntityId> {
        size_t operator()(const Lens::EntityId& entity) const noexcept { return std::hash<uint32_t>{}(entity.id); }
    };
} // std
