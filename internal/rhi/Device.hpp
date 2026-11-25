#pragma once

#include <lens/core/Immovable.hpp>
#include "util/Log.hpp"
#include "rhi/RenderTarget.hpp"
#include "rhi/Resources.hpp"
#include <functional>
#include <memory>
#include <span>
#include <string>

namespace Lens::Rhi {

    // A window as the graphics backend needs it. The platform layer produces one; the rhi never includes
    // platform code. `handle` is the platform's own window pointer (a GLFWwindow* today).
    struct NativeWindow {
        void* handle{nullptr};
        std::function<Extent()> framebufferSize; // current drawable size in pixels
    };

    // Memory the GPU work of this device uses, in bytes.
    struct MemoryUsage {
        uint64_t used{0};   // allocated by this device's buffers and textures
        uint64_t budget{0}; // what the driver is willing to give us (0 if unknown)
    };

    struct DeviceDesc {
        // The window the device will draw to. Needed up front because some APIs choose the GPU by what can
        // present to the window. Leave empty for headless use.
        const NativeWindow* window{nullptr};
        bool validation{true}; // extra error checking in debug builds
    };

    // The GPU and the factory for everything that lives on it.
    class Device : public Immovable {
    public:
        virtual ~Device() = default;

        [[nodiscard]] virtual std::string name() const = 0; // e.g. the GPU's name

        [[nodiscard]] virtual std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc, const void* initialData = nullptr) = 0;
        // `pixels` holds width * height * 4 bytes.
        [[nodiscard]] virtual std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels) = 0;
        [[nodiscard]] virtual std::unique_ptr<BindGroupLayout> createBindGroupLayout(const BindGroupLayoutDesc& desc) = 0;
        [[nodiscard]] virtual std::unique_ptr<BindGroup> createBindGroup(
                const BindGroupLayout& layout, std::span<const BindGroupEntry> entries) = 0;
        [[nodiscard]] virtual std::unique_ptr<Pipeline> createPipeline(const PipelineDesc& desc) = 0;

        [[nodiscard]] virtual std::unique_ptr<RenderTarget> createWindowTarget(const NativeWindow& window) = 0;
        // `samples` is the anti-aliasing of the image (see RenderTarget::samples); the picture read back is the resolved one.
        [[nodiscard]] virtual std::unique_ptr<OffscreenTarget> createOffscreenTarget(Extent extent, uint32_t samples = 1) = 0;

        // The sample counts the device can anti-alias with, as bits: bit n is set if a count of n is supported (so 1 | 2 | 4 | 8).
        // Always includes 1.
        [[nodiscard]] virtual uint32_t sampleCounts() const = 0;

        // Anisotropic filtering: the highest level the GPU supports (1 if none), and a ceiling that limits every texture
        // (a texture asks for its own level, and gets the lowest of that, the GPU's limit and this ceiling). Changing
        // the ceiling waits for the GPU and affects textures that already exist.
        [[nodiscard]] virtual float maxAnisotropy() const = 0;
        virtual void setAnisotropyCeiling(float ceiling) = 0;

        [[nodiscard]] virtual MemoryUsage memoryUsage() const = 0;

        // Blocks until the GPU has finished everything submitted so far.
        virtual void waitIdle() = 0;
    };

} // Lens::Rhi
