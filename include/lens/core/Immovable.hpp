#pragma once

namespace Lens {

    // Base class for objects that own a resource (a Vulkan handle, a window, ...). Copying such an object
    // would make two owners release the same resource, so copying and moving are both forbidden.
    class Immovable {
    protected:
        Immovable() = default;
        ~Immovable() = default;

    public:
        Immovable(const Immovable&) = delete;
        Immovable& operator=(const Immovable&) = delete;
        Immovable(Immovable&&) = delete;
        Immovable& operator=(Immovable&&) = delete;
    };

} // Lens
