#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>

namespace Lens {

    // An entity is just an id. What it is and does comes from the parts attached to it (see Scene).
    // The id contains a version, so the id of a destroyed entity is detected as invalid instead of
    // silently pointing at a newer entity that reused the slot.
    struct Entity {
        static constexpr uint32_t invalid = std::numeric_limits<uint32_t>::max();
        uint32_t id{invalid};

        [[nodiscard]] constexpr bool isNull() const noexcept { return id == invalid; }
        friend constexpr bool operator==(const Entity&, const Entity&) = default;
    };
    inline constexpr Entity NullEntity{};

    // References to things the engine owns. Small, copyable, and safe to store in your own classes.
    template<typename Tag>
    struct Handle {
        static constexpr uint32_t invalid = std::numeric_limits<uint32_t>::max();
        uint32_t index{invalid};

        [[nodiscard]] constexpr bool valid() const noexcept { return index != invalid; }
        friend constexpr bool operator==(const Handle&, const Handle&) = default;
    };

    struct MeshTag;
    struct TextureTag;
    struct MaterialTag;
    struct ModelTag;
    using MeshHandle = Handle<MeshTag>;         // a shape: vertices and triangles
    using TextureHandle = Handle<TextureTag>;   // a picture on the GPU that materials can use
    using MaterialHandle = Handle<MaterialTag>; // how a surface looks
    using ModelHandle = Handle<ModelTag>;       // an imported file: several meshes and materials

} // Lens

namespace std {
    template<>
    struct hash<Lens::Entity> {
        size_t operator()(const Lens::Entity& entity) const noexcept { return std::hash<uint32_t>{}(entity.id); }
    };
} // std
