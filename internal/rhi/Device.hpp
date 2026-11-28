#pragma once

#include <lens/core/Immovable.hpp>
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
        // A texture whose mip levels were compressed ahead of time (see CompressedTextureDesc): `data` holds all of them. Throws if the format is not compressed or not supported (supportsFormat), a size is zero,
        // or the levels do not add up to what the format needs.
        [[nodiscard]] virtual std::unique_ptr<Texture> createCompressedTexture(const CompressedTextureDesc& desc, const void* data) = 0;
        // Whether textures of the format can be made and sampled on this device (the compressed formats are optional on a GPU).
        [[nodiscard]] virtual bool supportsFormat(Format format) const = 0;
        // An image to draw into and read later (see RenderTextureDesc). Throws if the size is zero, the sample count is not supported or a format
        // cannot be used.
        [[nodiscard]] virtual std::unique_ptr<RenderTexture> createRenderTexture(const RenderTextureDesc& desc) = 0;
        [[nodiscard]] virtual std::unique_ptr<BindGroupLayout> createBindGroupLayout(const BindGroupLayoutDesc& desc) = 0;
        [[nodiscard]] virtual std::unique_ptr<BindGroup> createBindGroup(
                const BindGroupLayout& layout, std::span<const BindGroupEntry> entries) = 0;
        [[nodiscard]] virtual std::unique_ptr<Pipeline> createPipeline(const PipelineDesc& desc) = 0;

        [[nodiscard]] virtual std::unique_ptr<RenderTarget> createWindowTarget(const NativeWindow& window) = 0;
        // A picture that is never shown: 8-bit sRGB colour and depth. Anti-aliasing is not a property of a target but of what draws into it (see
        // RenderTextureDesc::samples): the scene is drawn into a multisampled render texture and brought here by a later pass.
        [[nodiscard]] virtual std::unique_ptr<OffscreenTarget> createOffscreenTarget(Extent extent) = 0;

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

        // The pixels of a render texture's image as they are stored (`bytesPerPixel` of its format each, rows from the top, no padding): attachment 0 is the colour image, 1 to 3 the extra ones. Waits for the
        // GPU, so it is slow: for tests and tools, not for a frame. The texture must have been drawn into, and its pass ended. Not for depth textures or cubes.
        [[nodiscard]] virtual std::vector<uint8_t> readRenderTexture(const RenderTexture& texture, uint32_t attachment = 0) = 0;
    };

} // Lens::Rhi
