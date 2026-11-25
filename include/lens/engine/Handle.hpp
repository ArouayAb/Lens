#pragma once

#include <cstdint>
#include <limits>

namespace Lens::Engine {

    // A small, copyable reference to an asset owned by Assets. Safer than a pointer: it stays valid when the
    // asset storage grows, and it can be stored in components.
    template<typename Tag>
    struct Handle {
        static constexpr uint32_t invalid = std::numeric_limits<uint32_t>::max();

        uint32_t index{invalid};

        [[nodiscard]] constexpr bool valid() const noexcept { return index != invalid; }
        friend constexpr bool operator==(const Handle&, const Handle&) = default;
    };

    struct MeshTag;
    struct MaterialTag;
    using MeshHandle = Handle<MeshTag>;
    using MaterialHandle = Handle<MaterialTag>;

} // Lens::Engine
