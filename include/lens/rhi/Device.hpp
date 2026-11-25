#pragma once

#include <lens/common/Immovable.hpp>
#include <lens/rhi/RenderTarget.hpp>
#include <lens/rhi/Resources.hpp>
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
        [[nodiscard]] virtual std::unique_ptr<OffscreenTarget> createOffscreenTarget(Extent extent) = 0;

        // Blocks until the GPU has finished everything submitted so far.
        virtual void waitIdle() = 0;
    };

} // Lens::Rhi
