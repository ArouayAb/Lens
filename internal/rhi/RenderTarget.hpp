#pragma once

#include <lens/core/Geometry.hpp>
#include <lens/core/Immovable.hpp>
#include "rhi/CommandList.hpp"
#include "rhi/Types.hpp"

namespace Lens::Rhi {

    // Something that can be drawn to, frame after frame: a window or an offscreen image.
    // The target owns the images, the synchronization and (for windows) resizing; users only see frames.
    class RenderTarget : public Immovable {
    public:
        virtual ~RenderTarget() = default;

        [[nodiscard]] virtual Extent extent() const = 0;
        [[nodiscard]] virtual Format colorFormat() const = 0;
        [[nodiscard]] virtual Format depthFormat() const = 0;

        // The CPU may get this many frames ahead of the GPU. Resources the CPU rewrites every frame (such as
        // uniform buffers) need one copy per frame; frameIndex() says which copy is free to use.
        [[nodiscard]] virtual uint32_t framesInFlight() const = 0;
        [[nodiscard]] virtual uint32_t frameIndex() const = 0;

        // Pacing of a window target. A set of VsyncMode bits says which modes it can do; asking for another one gives
        // On (which every window target supports). Targets that are not windows only know On.
        [[nodiscard]] virtual uint32_t supportedVsyncModes() const { return vsyncBit(VsyncMode::On); }
        [[nodiscard]] virtual VsyncMode vsync() const { return VsyncMode::On; }
        virtual void setVsync(VsyncMode /*mode*/) {}

        // Returns nullptr when nothing can be drawn right now (window minimized, swapchain being rebuilt):
        // skip the frame. Otherwise record into the returned list and call endFrame().
        [[nodiscard]] virtual CommandList* beginFrame() = 0;
        // Submits the recorded commands and, for windows, presents the image.
        virtual void endFrame() = 0;
    };

    // A target that is not shown on screen. Used for headless rendering, screenshots and tests.
    class OffscreenTarget : public RenderTarget {
    public:
        // Waits for the GPU and returns the last finished frame as 8-bit RGBA pixels.
        [[nodiscard]] virtual ImageData readback() = 0;
    };

} // Lens::Rhi
