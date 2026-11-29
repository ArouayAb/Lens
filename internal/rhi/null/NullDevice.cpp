#include "rhi/null/NullDevice.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <stdexcept>
#include "util/files/Pixels.hpp"

namespace Lens::Rhi::Null {

    namespace {

        class NullBuffer final : public Rhi::Buffer {
        public:
            NullBuffer(const BufferDesc& desc, const void* initialData, size_t& bytesInUse) :
                bytes_(desc.size), memory_(desc.memory), bytesInUse_(bytesInUse)
            {
                if (initialData != nullptr) {
                    std::memcpy(bytes_.data(), initialData, bytes_.size());
                }
                bytesInUse_ += bytes_.size();
            }
            ~NullBuffer() override { bytesInUse_ -= bytes_.size(); }

            [[nodiscard]] uint64_t size() const noexcept override {
                 return bytes_.size(); }

            void write(const void* data, uint64_t size, uint64_t offset) override
            {
                if (memory_ != MemoryKind::CpuWritable) {
                    throw std::logic_error("write() needs a CpuWritable buffer");
                }
                if (offset + size > bytes_.size()) {
                    throw std::out_of_range("write() past the end of the buffer");
                }
                std::memcpy(bytes_.data() + offset, data, size);
            }

            void read(void* destination, uint64_t size, uint64_t offset) const override
            {
                if (memory_ != MemoryKind::CpuReadable) throw std::logic_error("read() needs a CpuReadable buffer");
                if (offset + size > bytes_.size()) throw std::out_of_range("read() past the end of the buffer");
                std::memcpy(destination, bytes_.data() + offset, size);
            }

            [[nodiscard]] bool isReadable() const noexcept { return memory_ == MemoryKind::CpuReadable; }
            // What a copy leaves in the buffer: the null backend draws nothing, so the pixels are zeros.
            void clear() { std::fill(bytes_.begin(), bytes_.end(), std::byte{0}); }

        private:
            std::vector<std::byte> bytes_;
            MemoryKind memory_;
            size_t& bytesInUse_;
        };

        class NullTexture final : public Rhi::Texture {
        public:
            NullTexture(Extent extent, uint32_t mipLevels, Format format, size_t& bytesInUse) :
                extent_(extent), mipLevels_(mipLevels), format_(format), bytesInUse_(bytesInUse)
            {
                // The bytes of the format; every mip level is half as wide and high as the one before.
                uint32_t width = extent.width;
                uint32_t height = extent.height;
                for (uint32_t level = 0; level < mipLevels; ++level) {
                    bytes_ += levelBytes(format, width, height);
                    width = width > 1 ? width / 2 : 1;
                    height = height > 1 ? height / 2 : 1;
                }
                bytesInUse_ += bytes_;
            }
            ~NullTexture() override { bytesInUse_ -= bytes_; }
            [[nodiscard]] Extent extent() const noexcept override { return extent_; }
            [[nodiscard]] uint32_t mipLevels() const noexcept override { return mipLevels_; }
            [[nodiscard]] Format format() const noexcept override { return format_; }

        private:
            Extent extent_;
            uint32_t mipLevels_;
            Format format_;
            size_t& bytesInUse_;
            size_t bytes_{0};
        };

        // What the null backend knows about a render texture, shared with the bind groups that hold it: so using a texture in a way the real
        // backends would reject (reading it while it is drawn into, reading it before anything was drawn) is an error here too.
        struct RenderTextureState {
            bool alive{true};
            bool beingDrawn{false};     // a pass is drawing into it now
            std::vector<bool> drawn;    // for every part (the one image, or every face and mip level of a cube): a pass has drawn into it and ended
            // Readable once every part was drawn into.
            [[nodiscard]] bool ready() const
            {
                for (const bool part : drawn) {
                    if (!part) return false;
                }
                return !drawn.empty();
            }
        };

        class NullRenderTexture final : public Rhi::RenderTexture {
        public:
            NullRenderTexture(const RenderTextureDesc& desc, size_t& bytesInUse) : desc_(desc), bytesInUse_(bytesInUse)
            {
                const size_t pixels = static_cast<size_t>(desc.extent.width) * desc.extent.height;
                const auto bytesOf = [](Format format) -> size_t { return format == Format::Undefined ? 0 : (format == Format::Rgba16Float ? 8 : 4); };
                const size_t colorBytes = bytesOf(desc.colorFormat);
                bytes_ = pixels * colorBytes * (desc.samples > 1 ? 1 + desc.samples : 1); // the image that is read, and the multisampled one
                if (desc.depthFormat != Format::Undefined) bytes_ += pixels * 4 * desc.samples;
                for (const Format extra : desc.extraColorFormats) bytes_ += pixels * bytesOf(extra);
                if (desc.cube) {
                    bytes_ = 0;
                    uint32_t side = desc.extent.width;
                    for (uint32_t level = 0; level < desc.mipLevels; ++level) {
                        bytes_ += static_cast<size_t>(side) * side * colorBytes * 6;
                        side = side > 1 ? side / 2 : 1;
                    }
                }
                state_->drawn.assign(desc.cube ? static_cast<size_t>(6) * desc.mipLevels : 1, false);
                bytesInUse_ += bytes_;
            }
            ~NullRenderTexture() override
            {
                bytesInUse_ -= bytes_;
                state_->alive = false;
            }
            [[nodiscard]] Extent extent() const noexcept override {
                 return desc_.extent; }
            [[nodiscard]] uint32_t mipLevels() const noexcept override {
                 return desc_.mipLevels; }
            [[nodiscard]] bool isCube() const noexcept override {
                 return desc_.cube; }
            [[nodiscard]] Format colorFormat() const noexcept override {
                 return desc_.colorFormat; }
            [[nodiscard]] Format depthFormat() const noexcept override {
                 return desc_.depthFormat; }
            [[nodiscard]] uint32_t samples() const noexcept override {
                 return desc_.samples; }
            [[nodiscard]] uint32_t extraColorCount() const noexcept override {
                 return static_cast<uint32_t>(desc_.extraColorFormats.size()); }
            [[nodiscard]] const std::vector<Format>& extraColorFormats() const noexcept {
                 return desc_.extraColorFormats; }
            [[nodiscard]] const std::shared_ptr<RenderTextureState>& state() const noexcept {
                 return state_; }

        private:
            RenderTextureDesc desc_;
            size_t& bytesInUse_;
            size_t bytes_{0};
            std::shared_ptr<RenderTextureState> state_{std::make_shared<RenderTextureState>()};
        };

        class NullBindGroupLayout final : public Rhi::BindGroupLayout {
        public:
            explicit NullBindGroupLayout(BindGroupLayoutDesc desc) : desc_(std::move(desc)) {
            }
            [[nodiscard]] const BindGroupLayoutDesc& desc() const noexcept { return desc_; }

        private:
            BindGroupLayoutDesc desc_;
        };

        class NullBindGroup final : public Rhi::BindGroup {
        public:
            explicit NullBindGroup(std::vector<std::shared_ptr<RenderTextureState>> renderTextures) : renderTextures_(std::move(renderTextures)) {
            }
            [[nodiscard]] const std::vector<std::shared_ptr<RenderTextureState>>& renderTextures() const noexcept {
                 return renderTextures_; }

        private:
            std::vector<std::shared_ptr<RenderTextureState>> renderTextures_; // the render textures this group reads
        };
        class NullPipeline final : public Rhi::Pipeline {
        public:
            NullPipeline(uint32_t samples, Format colorFormat, std::vector<Format> extraColorFormats, Format depthFormat, bool needsVertices, bool needsInstances) :
                samples_(samples), colorFormat_(colorFormat), extraColorFormats_(std::move(extraColorFormats)), depthFormat_(depthFormat), needsVertices_(needsVertices), needsInstances_(needsInstances) {
            }
            [[nodiscard]] const std::vector<Format>& extraColorFormats() const noexcept { return extraColorFormats_; }
            [[nodiscard]] bool needsVertices() const noexcept { return needsVertices_; }
            [[nodiscard]] bool needsInstances() const noexcept { return needsInstances_; }
            [[nodiscard]] Format colorFormat() const noexcept { return colorFormat_; }
            [[nodiscard]] Format depthFormat() const noexcept { return depthFormat_; }
            [[nodiscard]] uint32_t samples() const noexcept { return samples_; }

        private:
            uint32_t samples_;
            Format colorFormat_;
            std::vector<Format> extraColorFormats_;
            Format depthFormat_;
            bool needsVertices_;
            bool needsInstances_;
        };

        class NullCommandList final : public Rhi::CommandList {
        public:
            explicit NullCommandList(NullStats& stats) : stats_(stats) {
            }

            void begin()
            {
                targetSamples_ = 1; // the frame's own target is never anti-aliased: that is done by a render texture
                passTexture_ = nullptr;
                rendering_ = false;
                pipelineSet_ = false;
                vertexBuffer_ = false;
                indexBuffer_ = false;
                instanceBuffer_ = false;
                openRegions_ = 0;
                regions_.clear();
            }
            [[nodiscard]] bool isRendering() const noexcept { return rendering_; }
            [[nodiscard]] int openRegions() const noexcept { return openRegions_; }
            // The names of the regions of this frame, in the order they began.
            [[nodiscard]] const std::vector<std::string>& regions() const noexcept { return regions_; }

            void beginRegion(const char* name) override
            {
                if (name == nullptr || *name == '\0') throw std::invalid_argument("A region needs a name");
                ++openRegions_;
                regions_.emplace_back(name);
                ++stats_.regions;
            }

            void endRegion() override
            {
                if (openRegions_ == 0) throw std::logic_error("endRegion without beginRegion");
                --openRegions_;
            }

            void beginRendering(const RenderingDesc& desc) override
            {
                if (rendering_) throw std::logic_error("beginRendering called twice");
                if (desc.keepColor) throw std::invalid_argument("Only a render texture can be drawn over: a frame's own image is cleared");
                rendering_ = true;
                targetSamples_ = 1;
                passTexture_ = nullptr;
                pipelineSet_ = false; // a pipeline of an earlier pass is not set in this one
                ++stats_.renderPasses;
                stats_.lastClearColor = desc.clearColor;
            }

            void beginRendering(Rhi::RenderTexture& target, const RenderingDesc& desc) override
            {
                if (rendering_) throw std::logic_error("beginRendering called twice");
                const auto* texture = dynamic_cast<const NullRenderTexture*>(&target);
                if (texture == nullptr) throw std::invalid_argument("A render texture from a different backend");
                if (texture->isCube()) throw std::invalid_argument("A cube texture is drawn into one face and mip level at a time");
                if (desc.keepColor) {
                    if (texture->samples() != 1 || texture->colorFormat() == Format::Undefined) throw std::invalid_argument("Only a render texture of one sample and a colour image can be drawn over");
                    if (!texture->state()->ready()) throw std::logic_error("A render texture that is drawn over must have been drawn into already");
                }
                passPart_ = 0;
                rendering_ = true;
                targetSamples_ = texture->samples();
                stats_.lastRenderTextureSamples = targetSamples_;
                stats_.lastRenderTextureFormat = texture->colorFormat();
                passTexture_ = texture;
                passState_ = texture->state();
                passState_->beingDrawn = true;
                pipelineSet_ = false;
                ++stats_.renderPasses;
                ++stats_.renderTexturePasses;
            }

            void beginRendering(Rhi::RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc) override
            {
                const auto* texture = dynamic_cast<const NullRenderTexture*>(&target);
                if (texture == nullptr) throw std::invalid_argument("A render texture from a different backend");
                if (!texture->isCube()) {
                    if (face != 0 || mip != 0) throw std::invalid_argument("Only a cube texture has faces and mip levels");
                    beginRendering(target, desc);
                    return;
                }
                if (face >= 6 || mip >= texture->mipLevels()) throw std::invalid_argument("A cube texture has six faces, and the mip levels it was made with");
                if (rendering_) throw std::logic_error("beginRendering called twice");
                rendering_ = true;
                targetSamples_ = 1;
                stats_.lastRenderTextureSamples = 1;
                stats_.lastRenderTextureFormat = texture->colorFormat();
                passTexture_ = texture;
                passState_ = texture->state();
                passState_->beingDrawn = true;
                passPart_ = static_cast<size_t>(face) * texture->mipLevels() + mip;
                pipelineSet_ = false;
                ++stats_.renderPasses;
                ++stats_.renderTexturePasses;
            }

            void endRendering() override
            {
                if (!rendering_) throw std::logic_error("endRendering without beginRendering");
                rendering_ = false;
                if (passState_) {
                    passState_->beingDrawn = false;
                    passState_->drawn[passPart_] = true; // readable by the passes that follow, once every part is
                    passState_.reset();
                }
                passTexture_ = nullptr;
            }

            void setViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override
            {
                requireRendering("setViewport");
                if (width == 0 || height == 0) throw std::invalid_argument("setViewport needs a rectangle with some size");
                if (passTexture_ != nullptr) {
                    const Rhi::Extent extent = passTexture_->extent();
                    if (static_cast<uint64_t>(x) + width > extent.width || static_cast<uint64_t>(y) + height > extent.height) {
                        throw std::invalid_argument("setViewport: the rectangle is not inside the render texture");
                    }
                }
                ++stats_.viewports;
            }

            void setPipeline(const Rhi::Pipeline& pipeline) override
            {
                requireRendering("setPipeline");
                const auto* nullPipeline = dynamic_cast<const NullPipeline*>(&pipeline);
                if (nullPipeline == nullptr) throw std::invalid_argument("Pipeline from a different backend");
                if (nullPipeline->samples() != targetSamples_) {
                    throw std::logic_error("The pipeline was made for " + std::to_string(nullPipeline->samples()) +
                                           " samples but the target has " + std::to_string(targetSamples_));
                }
                if (passTexture_ != nullptr) {
                    if (nullPipeline->colorFormat() != passTexture_->colorFormat()) throw std::logic_error("The pipeline's colour format is not the render texture's");
                    if (nullPipeline->extraColorFormats() != passTexture_->extraColorFormats()) throw std::logic_error("The pipeline's extra outputs are not the render texture's extra images");
                    if (nullPipeline->depthFormat() != passTexture_->depthFormat()) throw std::logic_error("The pipeline's depth format is not the render texture's");
                }
                pipelineSet_ = true;
                pipelineNeedsVertices_ = nullPipeline->needsVertices();
                pipelineNeedsInstances_ = nullPipeline->needsInstances();
                ++stats_.pipelineBinds;
            }

            void setBindGroup(uint32_t, const Rhi::BindGroup& group) override
            {
                requireRendering("setBindGroup");
                if (!pipelineSet_) throw std::logic_error("setBindGroup before setPipeline");
                if (const auto* nullGroup = dynamic_cast<const NullBindGroup*>(&group)) {
                    for (const std::shared_ptr<RenderTextureState>& texture : nullGroup->renderTextures()) {
                        if (!texture->alive) throw std::logic_error("A bind group holds a render texture that no longer exists");
                        if (texture->beingDrawn) throw std::logic_error("A render texture cannot be read in the pass that draws into it");
                        if (!texture->ready()) throw std::logic_error("A render texture was read before anything was drawn into it");
                    }
                }
                ++stats_.bindGroupBinds;
            }

            void pushConstants(const void*, uint32_t size) override
            {
                requireRendering("pushConstants");
                if (!pipelineSet_) throw std::logic_error("pushConstants before setPipeline");
                stats_.pushConstantBytes += size;
            }

            void setVertexBuffer(const Rhi::Buffer&) override
            {
                requireRendering("setVertexBuffer");
                vertexBuffer_ = true;
            }
            void setInstanceBuffer(const Rhi::Buffer&) override
            {
                requireRendering("setInstanceBuffer");
                instanceBuffer_ = true;
            }
            void setIndexBuffer(const Rhi::Buffer&) override
            {
                requireRendering("setIndexBuffer");
                indexBuffer_ = true;
            }

            void draw(uint32_t vertexCount) override
            {
                requireRendering("draw");
                if (!pipelineSet_) throw std::logic_error("draw before setPipeline");
                if (pipelineNeedsVertices_ && !vertexBuffer_) throw std::logic_error("draw without a vertex buffer");
                ++stats_.draws;
                ++stats_.unindexedDraws;
                stats_.vertices += vertexCount;
            }

            void drawInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t) override
            {
                requireRendering("drawInstanced");
                if (!pipelineSet_) throw std::logic_error("drawInstanced before setPipeline");
                if (pipelineNeedsVertices_ && !vertexBuffer_) throw std::logic_error("drawInstanced without a vertex buffer");
                if (pipelineNeedsInstances_ && !instanceBuffer_) throw std::logic_error("drawInstanced without an instance buffer, for a pipeline that has per-instance data");
                ++stats_.draws;
                ++stats_.unindexedDraws;
                stats_.vertices += static_cast<size_t>(vertexCount) * instanceCount;
                stats_.instances += instanceCount;
            }

            void copyToBuffer(const Rhi::RenderTexture& source, Rhi::Buffer& destination) override
            {
                if (rendering_) throw std::logic_error("copyToBuffer must be called outside a pass");
                auto* buffer = dynamic_cast<NullBuffer*>(&destination);
                if (buffer == nullptr || !buffer->isReadable()) throw std::invalid_argument("copyToBuffer needs a CpuReadable buffer");
                const uint32_t pixelBytes = bytesPerPixel(source.colorFormat());
                if (source.isCube() || source.samples() != 1 || pixelBytes == 0) throw std::invalid_argument("copyToBuffer needs a flat, single-sample colour texture of an uncompressed format");
                if (buffer->size() < static_cast<uint64_t>(source.extent().width) * source.extent().height * pixelBytes) throw std::invalid_argument("copyToBuffer: the buffer is too small for the texture");
                buffer->clear();
                ++stats_.copiesToBuffer;
            }

            void drawIndexed(uint32_t indexCount) override { drawIndexedInstanced(indexCount, 1, 0); }

            void drawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t) override
            {
                requireRendering("drawIndexed");
                if (!pipelineSet_) throw std::logic_error("drawIndexed before setPipeline");
                if (!vertexBuffer_ || !indexBuffer_) throw std::logic_error("drawIndexed without vertex and index buffers");
                if (pipelineNeedsInstances_ && !instanceBuffer_) throw std::logic_error("drawIndexed without an instance buffer, for a pipeline that has per-instance data");
                ++stats_.draws;
                stats_.indices += static_cast<size_t>(indexCount) * instanceCount;
                stats_.instances += instanceCount;
            }

        private:
            void requireRendering(const char* what) const
            {
                if (!rendering_) throw std::logic_error(std::string(what) + " outside beginRendering/endRendering");
            }

            NullStats& stats_;
            uint32_t targetSamples_{1}; // of whatever the open pass draws into
            const NullRenderTexture* passTexture_{nullptr};
            std::shared_ptr<RenderTextureState> passState_;
            size_t passPart_{0}; // which part of the render texture the open pass draws into
            int openRegions_{0};
            std::vector<std::string> regions_;
            bool rendering_{false};
            bool pipelineSet_{false};
            bool pipelineNeedsVertices_{true};
            bool pipelineNeedsInstances_{false};
            bool instanceBuffer_{false};
            bool vertexBuffer_{false};
            bool indexBuffer_{false};
        };

        // Serves as window target and as offscreen target.
        void requireSupportedSamples(uint32_t samples)
        {
            if (samples != 1 && samples != 2 && samples != 4 && samples != 8) {
                throw std::invalid_argument("The sample count must be 1, 2, 4 or 8 (got " + std::to_string(samples) + ")");
            }
        }

        class NullTarget final : public Rhi::OffscreenTarget {
        public:
            NullTarget(NullStats& stats, Extent extent, std::function<Extent()> sizeSource) :
                stats_(stats), extent_(extent), sizeSource_(std::move(sizeSource)), commandList_(stats)
            {
                ++stats_.targets;
            }

            [[nodiscard]] const std::vector<GpuTiming>& gpuTimings() const override { return timings_; }
            [[nodiscard]] Extent extent() const override { return extent_; }
            [[nodiscard]] Format colorFormat() const override { return Format::Rgba8Srgb; }
            [[nodiscard]] Format depthFormat() const override { return Format::Depth32Float; }
            [[nodiscard]] uint32_t framesInFlight() const override { return framesInFlight_; }
            // The null backend accepts every pacing mode, so tests can exercise all of them.
            [[nodiscard]] uint32_t supportedVsyncModes() const override {
                return vsyncBit(VsyncMode::Off) | vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::LowLatency);
            }
            [[nodiscard]] VsyncMode vsync() const override { return vsync_; }
            void setVsync(VsyncMode mode) override { vsync_ = mode; }
            [[nodiscard]] uint32_t frameIndex() const override { return frameIndex_; }

            [[nodiscard]] Rhi::CommandList* beginFrame() override
            {
                if (frameOpen_) throw std::logic_error("beginFrame called twice without endFrame");
                if (sizeSource_) {
                    const Extent size = sizeSource_();
                    if (size.width == 0 || size.height == 0) { return nullptr; } // minimized: skip the frame
                    extent_ = size;
                }
                frameOpen_ = true;
                commandList_.begin();
                return &commandList_;
            }

            void endFrame() override
            {
                if (!frameOpen_) return;
                if (commandList_.isRendering()) throw std::logic_error("endFrame while still rendering");
                if (commandList_.openRegions() != 0) throw std::logic_error("endFrame with a region that was not ended");
                frameOpen_ = false;
                // The null backend does no GPU work, so every region took no time; the names are what tests look at.
                timings_.clear();
                for (const std::string& name : commandList_.regions()) timings_.push_back({name, 0.0});
                ++stats_.frames;
                frameIndex_ = (frameIndex_ + 1) % framesInFlight_;
            }

            // The null backend "renders" only the clear colour.
            [[nodiscard]] ImageData readback() override
            {
                ImageData image{extent_.width, extent_.height, {}};
                image.pixels.resize(Internal::rgbaByteCount(extent_.width, extent_.height));
                for (size_t i = 0; i < image.pixels.size(); i += 4) {
                    for (size_t c = 0; c < 4; ++c) {
                        image.pixels[i + c] = static_cast<uint8_t>(std::clamp(stats_.lastClearColor[c], 0.0f, 1.0f) * 255.0f + 0.5f);
                    }
                }
                return image;
            }

        private:
            static constexpr uint32_t framesInFlight_ = 2;

            NullStats& stats_;
            Extent extent_;
            std::function<Extent()> sizeSource_;
            NullCommandList commandList_;
            uint32_t frameIndex_{0};
            VsyncMode vsync_{VsyncMode::On};
            std::vector<GpuTiming> timings_;
            bool frameOpen_{false};
        };

    } // namespace

    std::unique_ptr<Rhi::Buffer> NullDevice::createBuffer(const BufferDesc& desc, const void* initialData)
    {
        ++stats_.buffers;
        return std::make_unique<NullBuffer>(desc, initialData, stats_.bytesInUse);
    }

    std::unique_ptr<Rhi::Texture> NullDevice::createTexture(const TextureDesc& desc, const void* pixels)
    {
        if (pixels == nullptr) throw std::invalid_argument("createTexture needs pixels");
        if (desc.width == 0 || desc.height == 0) throw std::invalid_argument("createTexture needs a size");
        const uint32_t fullChain = fullMipChain(desc.width, desc.height);
        if (desc.mipLevels > fullChain) throw std::invalid_argument("A texture cannot have more mip levels than a full chain");
        if (desc.sampler.anisotropy < 1.0f) throw std::invalid_argument("Anisotropy is at least 1 (1 means off)");
        const uint32_t mipLevels = desc.mipLevels == 0 ? fullChain : desc.mipLevels;
        ++stats_.textures;
        stats_.textureMipLevels += mipLevels;
        return std::make_unique<NullTexture>(Extent{desc.width, desc.height}, mipLevels, desc.format, stats_.bytesInUse);
    }

    std::unique_ptr<Rhi::Texture> NullDevice::createCompressedTexture(const CompressedTextureDesc& desc, const void* data)
    {
        if (data == nullptr) throw std::invalid_argument("createCompressedTexture needs data");
        if (!isCompressed(desc.format)) throw std::invalid_argument("createCompressedTexture needs a compressed format");
        if (desc.width == 0 || desc.height == 0) throw std::invalid_argument("createCompressedTexture needs a size");
        if (desc.levels.empty() || desc.levels.size() > fullMipChain(desc.width, desc.height)) throw std::invalid_argument("A compressed texture needs from one mip level to a full chain");
        if (desc.sampler.anisotropy < 1.0f) throw std::invalid_argument("Anisotropy is at least 1 (1 means off)");
        uint32_t width = desc.width;
        uint32_t height = desc.height;
        for (const uint64_t size : desc.levels) {
            if (size != levelBytes(desc.format, width, height)) throw std::invalid_argument("A compressed level has not the size its format needs");
            width = width > 1 ? width / 2 : 1;
            height = height > 1 ? height / 2 : 1;
        }
        ++stats_.textures;
        stats_.textureMipLevels += desc.levels.size();
        return std::make_unique<NullTexture>(Extent{desc.width, desc.height}, static_cast<uint32_t>(desc.levels.size()), desc.format, stats_.bytesInUse);
    }

    bool NullDevice::supportsFormat(Format) const
    {
        return true; // it draws nothing, so any format is as good as another
    }

    std::vector<uint8_t> NullDevice::readRenderTexture(const RenderTexture& texture, uint32_t attachment)
    {
        const auto* null = dynamic_cast<const NullRenderTexture*>(&texture);
        if (null == nullptr) throw std::invalid_argument("A render texture from a different backend");
        if (null->isCube() || null->colorFormat() == Format::Undefined) throw std::invalid_argument("Only the colour images of a flat render texture can be read back");
        if (attachment > null->extraColorCount()) throw std::invalid_argument("The render texture does not have that attachment");
        if (null->state()->beingDrawn) throw std::logic_error("A render texture cannot be read back while a pass draws into it");
        if (!null->state()->ready()) throw std::logic_error("A render texture was read back before anything was drawn into it");
        const Format format = attachment == 0 ? null->colorFormat() : null->extraColorFormats()[attachment - 1];
        return std::vector<uint8_t>(static_cast<size_t>(null->extent().width) * null->extent().height * bytesPerPixel(format), 0); // the null backend draws nothing
    }

    std::unique_ptr<Rhi::RenderTexture> NullDevice::createRenderTexture(const RenderTextureDesc& desc)
    {
        if (desc.extent.width == 0 || desc.extent.height == 0) throw std::invalid_argument("A render texture needs a size");
        const bool depthOnly = desc.colorFormat == Format::Undefined;
        if (!depthOnly && desc.colorFormat != Format::Rgba16Float && desc.colorFormat != Format::Rgba8Unorm && desc.colorFormat != Format::Rgba8Srgb) {
            throw std::invalid_argument("A render texture's colour format must be Rgba16Float, Rgba8Unorm or Rgba8Srgb, or Undefined for a depth texture");
        }
        if (depthOnly && (desc.depthFormat == Format::Undefined || desc.samples != 1)) {
            throw std::invalid_argument("A depth texture needs a depth format and one sample");
        }
        if (desc.depthFormat != Format::Undefined && desc.depthFormat != Format::Depth32Float) {
            throw std::invalid_argument("A render texture's depth format must be Depth32Float, or Undefined for none");
        }
        requireSupportedSamples(desc.samples);
        if (!desc.extraColorFormats.empty()) {
            if (depthOnly || desc.cube || desc.samples != 1) throw std::invalid_argument("Extra colour images need a colour image, one sample and no cube");
            if (desc.extraColorFormats.size() > maxExtraColorAttachments) throw std::invalid_argument("A render texture has at most " + std::to_string(maxExtraColorAttachments) + " extra colour images");
            for (const Format format : desc.extraColorFormats) {
                if (format != Format::Rgba16Float && format != Format::Rg16Float && format != Format::Rgba8Unorm) throw std::invalid_argument("An extra colour image must be Rgba16Float, Rg16Float or Rgba8Unorm");
            }
        }
        if (desc.cube) {
            if (depthOnly || desc.depthFormat != Format::Undefined || desc.samples != 1) throw std::invalid_argument("A cube texture needs a colour format, one sample and no depth");
            if (desc.extent.width != desc.extent.height) throw std::invalid_argument("The faces of a cube texture are square");
        }
        if (desc.mipLevels == 0 || desc.mipLevels > fullMipChain(desc.extent.width, desc.extent.height)) {
            throw std::invalid_argument("A render texture cannot have more mip levels than a full chain");
        }
        if (desc.mipLevels > 1 && !desc.cube) throw std::invalid_argument("Only a cube texture has mip levels");
        ++stats_.renderTextures;
        return std::make_unique<NullRenderTexture>(desc, stats_.bytesInUse);
    }

    void NullDevice::setAnisotropyCeiling(float ceiling)
    {
        if (ceiling < 1.0f) throw std::invalid_argument("The anisotropy ceiling is at least 1 (1 means off)");
        stats_.anisotropyCeiling = ceiling;
        ++stats_.anisotropyChanges;
    }

    std::unique_ptr<Rhi::BindGroupLayout> NullDevice::createBindGroupLayout(const BindGroupLayoutDesc& desc)
    {
        ++stats_.bindGroupLayouts;
        return std::make_unique<NullBindGroupLayout>(desc);
    }

    std::unique_ptr<Rhi::BindGroup> NullDevice::createBindGroup(
            const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
        const auto* nullLayout = dynamic_cast<const NullBindGroupLayout*>(&layout);
        if (nullLayout == nullptr) throw std::invalid_argument("Layout from a different backend");

        // Check that every entry matches a binding of the layout and carries the right kind of resource.
        for (const BindGroupEntry& entry : entries) {
            const BindingDesc* binding = nullptr;
            for (const BindingDesc& candidate : nullLayout->desc().bindings) {
                if (candidate.binding == entry.binding) binding = &candidate;
            }
            if (binding == nullptr) throw std::invalid_argument("Bind group entry for a binding the layout does not have");
            if (binding->type == BindingType::UniformBuffer && entry.buffer == nullptr) {
                throw std::invalid_argument("Uniform binding without a buffer");
            }
            if (binding->type == BindingType::SampledTexture && entry.texture == nullptr) {
                throw std::invalid_argument("Texture binding without a texture");
            }
        }
        ++stats_.bindGroups;
        std::vector<std::shared_ptr<RenderTextureState>> renderTextures;
        for (const BindGroupEntry& entry : entries) {
            if (const auto* renderTexture = dynamic_cast<const NullRenderTexture*>(entry.texture)) {
                if (entry.attachment > renderTexture->extraColorCount()) throw std::invalid_argument("A bind group entry names an attachment that the render texture does not have");
                renderTextures.push_back(renderTexture->state());
            } else if (entry.attachment != 0) {
                throw std::invalid_argument("Only a render texture has attachments");
            }
        }
        return std::make_unique<NullBindGroup>(std::move(renderTextures));
    }

    std::unique_ptr<Rhi::Pipeline> NullDevice::createPipeline(const PipelineDesc& desc)
    {
        if (desc.shader.empty()) throw std::invalid_argument("A pipeline needs a shader name");
        if (desc.vertexLayout.none && !desc.vertexLayout.attributes.empty()) {
            throw std::invalid_argument("A pipeline with no vertex input cannot have vertex attributes");
        }
        if (!desc.vertexLayout.attributes.empty()) {
            if (desc.vertexLayout.stride == 0) throw std::invalid_argument("A vertex layout needs a stride");
            for (size_t i = 0; i < desc.vertexLayout.attributes.size(); ++i) {
                const VertexAttribute& attribute = desc.vertexLayout.attributes[i];
                if (attribute.offset + vertexFormatSize(attribute.format) > desc.vertexLayout.stride) {
                    throw std::invalid_argument("A vertex attribute reaches past the end of the vertex");
                }
                for (size_t j = i + 1; j < desc.vertexLayout.attributes.size(); ++j) {
                    if (desc.vertexLayout.attributes[j].location == attribute.location) {
                        throw std::invalid_argument("Two vertex attributes use the same shader input");
                    }
                }
            }
        }
        if (!desc.instanceLayout.attributes.empty()) {
            if (desc.instanceLayout.stride == 0) throw std::invalid_argument("An instance layout needs a stride");
            for (size_t i = 0; i < desc.instanceLayout.attributes.size(); ++i) {
                const VertexAttribute& attribute = desc.instanceLayout.attributes[i];
                if (attribute.offset + vertexFormatSize(attribute.format) > desc.instanceLayout.stride) {
                    throw std::invalid_argument("An instance attribute reaches past the end of the instance");
                }
                for (const VertexAttribute& other : desc.vertexLayout.attributes) {
                    if (other.location == attribute.location) throw std::invalid_argument("An instance attribute uses the same shader input as a vertex attribute");
                }
                for (size_t j = i + 1; j < desc.instanceLayout.attributes.size(); ++j) {
                    if (desc.instanceLayout.attributes[j].location == attribute.location) throw std::invalid_argument("Two instance attributes use the same shader input");
                }
            }
        } else if (desc.instanceLayout.stride != 0) {
            throw std::invalid_argument("An instance layout with a stride needs attributes");
        }
        requireSupportedSamples(desc.samples);
        for (const UniformBlockSize& block : desc.uniformBlockSizes) {
            // A size for a binding that is not a uniform buffer of the pipeline's layouts is a mistake.
            bool found = false;
            if (block.set < desc.bindGroupLayouts.size()) {
                if (const auto* layout = dynamic_cast<const NullBindGroupLayout*>(desc.bindGroupLayouts[block.set])) {
                    for (const BindingDesc& binding : layout->desc().bindings) {
                        if (binding.binding == block.binding && binding.type == BindingType::UniformBuffer) found = true;
                    }
                }
            }
            if (!found) {
                throw std::invalid_argument("A uniform block size was given for set " + std::to_string(block.set) + " binding " +
                                            std::to_string(block.binding) + ", which is not a uniform buffer of the pipeline");
            }
        }
        ++stats_.pipelines;
        if (desc.blend != BlendMode::None) ++stats_.blendedPipelines;
        if (desc.blend == BlendMode::Additive) ++stats_.additivePipelines;
        return std::make_unique<NullPipeline>(desc.samples, desc.colorFormat, desc.extraColorFormats, desc.depthFormat, !desc.vertexLayout.none, !desc.instanceLayout.attributes.empty());
    }

    std::unique_ptr<Rhi::RenderTarget> NullDevice::createWindowTarget(const Rhi::NativeWindow& window)
    {
        const Extent initial = window.framebufferSize ? window.framebufferSize() : Extent{1280, 720};
        return std::make_unique<NullTarget>(stats_, initial, window.framebufferSize);
    }

    std::unique_ptr<OffscreenTarget> NullDevice::createOffscreenTarget(Extent extent)
    {
        return std::make_unique<NullTarget>(stats_, extent, nullptr);
    }

    std::unique_ptr<Rhi::Device> createNullDevice(const Rhi::DeviceDesc&)
    {
        return std::make_unique<NullDevice>();
    }

} // Lens::Rhi::Null
