#include "rhi/null/NullDevice.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <stdexcept>

namespace Lens::Rhi::Null {

    namespace {

        class NullBuffer final : public Rhi::Buffer {
        public:
            NullBuffer(const BufferDesc& desc, const void* initialData, size_t& bytesInUse) :
                bytes_(desc.size), memory_(desc.memory), bytesInUse_(bytesInUse)
            {
                LENS_LOG_BEGIN(debug, "NullBuffer::NullBuffer", desc, initialData, bytesInUse);
                if (initialData != nullptr) {
                    std::memcpy(bytes_.data(), initialData, bytes_.size());
                }
                bytesInUse_ += bytes_.size();
                LENS_LOG_END(debug, "NullBuffer::NullBuffer");
            }
            ~NullBuffer() override {
                LENS_LOG_BEGIN(debug, "NullBuffer::~NullBuffer"); bytesInUse_ -= bytes_.size();  LENS_LOG_END(debug, "NullBuffer::~NullBuffer"); }

            [[nodiscard]] uint64_t size() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullBuffer::size"); LENS_RETURN(debug, "NullBuffer::size", bytes_.size()); }

            void write(const void* data, uint64_t size, uint64_t offset) override
            {
                LENS_LOG_BEGIN(trace, "NullBuffer::write", data, size, offset);
                if (memory_ != MemoryKind::CpuWritable) {
                    throw std::logic_error("write() needs a CpuWritable buffer");
                }
                if (offset + size > bytes_.size()) {
                    throw std::out_of_range("write() past the end of the buffer");
                }
                std::memcpy(bytes_.data() + offset, data, size);
                LENS_LOG_END(trace, "NullBuffer::write");
            }

        private:
            std::vector<std::byte> bytes_;
            MemoryKind memory_;
            size_t& bytesInUse_;
        };

        class NullTexture final : public Rhi::Texture {
        public:
            NullTexture(Extent extent, uint32_t mipLevels, size_t& bytesInUse) :
                extent_(extent), mipLevels_(mipLevels), bytesInUse_(bytesInUse)
            {
                LENS_LOG_BEGIN(debug, "NullTexture::NullTexture", extent, mipLevels, bytesInUse);
                // 4 bytes per pixel; every mip level is half as wide and high as the one before.
                uint32_t width = extent.width;
                uint32_t height = extent.height;
                for (uint32_t level = 0; level < mipLevels; ++level) {
                    bytes_ += static_cast<size_t>(width) * height * 4;
                    width = width > 1 ? width / 2 : 1;
                    height = height > 1 ? height / 2 : 1;
                }
                bytesInUse_ += bytes_;
                LENS_LOG_END(debug, "NullTexture::NullTexture");
            }
            ~NullTexture() override {
                LENS_LOG_BEGIN(debug, "NullTexture::~NullTexture"); bytesInUse_ -= bytes_;  LENS_LOG_END(debug, "NullTexture::~NullTexture"); }
            [[nodiscard]] Extent extent() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullTexture::extent"); { LENS_LOG_END(debug, "NullTexture::extent", extent_); return extent_; } }
            [[nodiscard]] uint32_t mipLevels() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullTexture::mipLevels"); { LENS_LOG_END(debug, "NullTexture::mipLevels", mipLevels_); return mipLevels_; } }

        private:
            Extent extent_;
            uint32_t mipLevels_;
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
                LENS_LOG_BEGIN(debug, "RenderTextureState::ready");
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
                LENS_LOG_BEGIN(debug, "NullRenderTexture::NullRenderTexture", desc, bytesInUse);
                const size_t pixels = static_cast<size_t>(desc.extent.width) * desc.extent.height;
                const size_t colorBytes = desc.colorFormat == Format::Undefined ? 0 : (desc.colorFormat == Format::Rgba16Float ? 8 : 4);
                bytes_ = pixels * colorBytes * (desc.samples > 1 ? 1 + desc.samples : 1); // the image that is read, and the multisampled one
                if (desc.depthFormat != Format::Undefined) bytes_ += pixels * 4 * desc.samples;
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
                LENS_LOG_END(debug, "NullRenderTexture::NullRenderTexture");
            }
            ~NullRenderTexture() override
            {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::~NullRenderTexture");
                bytesInUse_ -= bytes_;
                state_->alive = false;
                LENS_LOG_END(debug, "NullRenderTexture::~NullRenderTexture");
            }
            [[nodiscard]] Extent extent() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::extent"); LENS_RETURN(debug, "NullRenderTexture::extent", desc_.extent); }
            [[nodiscard]] uint32_t mipLevels() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::mipLevels"); LENS_RETURN(debug, "NullRenderTexture::mipLevels", desc_.mipLevels); }
            [[nodiscard]] bool isCube() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::isCube"); LENS_RETURN(debug, "NullRenderTexture::isCube", desc_.cube); }
            [[nodiscard]] Format colorFormat() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::colorFormat"); LENS_RETURN(debug, "NullRenderTexture::colorFormat", desc_.colorFormat); }
            [[nodiscard]] Format depthFormat() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::depthFormat"); LENS_RETURN(debug, "NullRenderTexture::depthFormat", desc_.depthFormat); }
            [[nodiscard]] uint32_t samples() const noexcept override {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::samples"); LENS_RETURN(debug, "NullRenderTexture::samples", desc_.samples); }
            [[nodiscard]] const std::shared_ptr<RenderTextureState>& state() const noexcept {
                LENS_LOG_BEGIN(debug, "NullRenderTexture::state"); return state_; }

        private:
            RenderTextureDesc desc_;
            size_t& bytesInUse_;
            size_t bytes_{0};
            std::shared_ptr<RenderTextureState> state_{std::make_shared<RenderTextureState>()};
        };

        class NullBindGroupLayout final : public Rhi::BindGroupLayout {
        public:
            explicit NullBindGroupLayout(BindGroupLayoutDesc desc) : desc_(std::move(desc)) {
                LENS_LOG_BEGIN(debug, "NullBindGroupLayout::NullBindGroupLayout", desc);
                LENS_LOG_END(debug, "NullBindGroupLayout::NullBindGroupLayout");
            }
            [[nodiscard]] const BindGroupLayoutDesc& desc() const noexcept {
                LENS_LOG_BEGIN(debug, "NullBindGroupLayout::desc"); { LENS_LOG_END(debug, "NullBindGroupLayout::desc", desc_); return desc_; } }

        private:
            BindGroupLayoutDesc desc_;
        };

        class NullBindGroup final : public Rhi::BindGroup {
        public:
            explicit NullBindGroup(std::vector<std::shared_ptr<RenderTextureState>> renderTextures) : renderTextures_(std::move(renderTextures)) {
                LENS_LOG_BEGIN(debug, "NullBindGroup::NullBindGroup", renderTextures);
                LENS_LOG_END(debug, "NullBindGroup::NullBindGroup");
            }
            [[nodiscard]] const std::vector<std::shared_ptr<RenderTextureState>>& renderTextures() const noexcept {
                LENS_LOG_BEGIN(debug, "NullBindGroup::renderTextures"); return renderTextures_; }

        private:
            std::vector<std::shared_ptr<RenderTextureState>> renderTextures_; // the render textures this group reads
        };
        class NullPipeline final : public Rhi::Pipeline {
        public:
            NullPipeline(uint32_t samples, Format colorFormat, Format depthFormat, bool needsVertices) :
                samples_(samples), colorFormat_(colorFormat), depthFormat_(depthFormat), needsVertices_(needsVertices) {
                LENS_LOG_BEGIN(debug, "NullPipeline::NullPipeline", samples, colorFormat, depthFormat, needsVertices);
                LENS_LOG_END(debug, "NullPipeline::NullPipeline");
            }
            [[nodiscard]] bool needsVertices() const noexcept {
                LENS_LOG_BEGIN(debug, "NullPipeline::needsVertices"); { LENS_LOG_END(debug, "NullPipeline::needsVertices", needsVertices_); return needsVertices_; } }
            [[nodiscard]] Format colorFormat() const noexcept {
                LENS_LOG_BEGIN(debug, "NullPipeline::colorFormat"); { LENS_LOG_END(debug, "NullPipeline::colorFormat", colorFormat_); return colorFormat_; } }
            [[nodiscard]] Format depthFormat() const noexcept {
                LENS_LOG_BEGIN(debug, "NullPipeline::depthFormat"); { LENS_LOG_END(debug, "NullPipeline::depthFormat", depthFormat_); return depthFormat_; } }
            [[nodiscard]] uint32_t samples() const noexcept {
                LENS_LOG_BEGIN(debug, "NullPipeline::samples"); { LENS_LOG_END(debug, "NullPipeline::samples", samples_); return samples_; } }

        private:
            uint32_t samples_;
            Format colorFormat_;
            Format depthFormat_;
            bool needsVertices_;
        };

        class NullCommandList final : public Rhi::CommandList {
        public:
            explicit NullCommandList(NullStats& stats) : stats_(stats) {
                LENS_LOG_BEGIN(trace, "NullCommandList::NullCommandList", stats);
                LENS_LOG_END(trace, "NullCommandList::NullCommandList");
            }

            void begin()
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::begin");
                targetSamples_ = 1; // the frame's own target is never anti-aliased: that is done by a render texture
                passTexture_ = nullptr;
                rendering_ = false;
                pipelineSet_ = false;
                vertexBuffer_ = false;
                indexBuffer_ = false;
                openRegions_ = 0;
                regions_.clear();
                LENS_LOG_END(trace, "NullCommandList::begin");
            }
            [[nodiscard]] bool isRendering() const noexcept {
                LENS_LOG_BEGIN(trace, "NullCommandList::isRendering"); { LENS_LOG_END(trace, "NullCommandList::isRendering", rendering_); return rendering_; } }
            [[nodiscard]] int openRegions() const noexcept {
                LENS_LOG_BEGIN(trace, "NullCommandList::openRegions"); { LENS_LOG_END(trace, "NullCommandList::openRegions", openRegions_); return openRegions_; } }
            // The names of the regions of this frame, in the order they began.
            [[nodiscard]] const std::vector<std::string>& regions() const noexcept {
                LENS_LOG_BEGIN(trace, "NullCommandList::regions"); { LENS_LOG_END(trace, "NullCommandList::regions", regions_); return regions_; } }

            void beginRegion(const char* name) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::beginRegion", name);
                if (name == nullptr || *name == '\0') throw std::invalid_argument("A region needs a name");
                ++openRegions_;
                regions_.emplace_back(name);
                ++stats_.regions;
                LENS_LOG_END(trace, "NullCommandList::beginRegion");
            }

            void endRegion() override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::endRegion");
                if (openRegions_ == 0) throw std::logic_error("endRegion without beginRegion");
                --openRegions_;
                LENS_LOG_END(trace, "NullCommandList::endRegion");
            }

            void beginRendering(const RenderingDesc& desc) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::beginRendering", desc);
                if (rendering_) throw std::logic_error("beginRendering called twice");
                rendering_ = true;
                targetSamples_ = 1;
                passTexture_ = nullptr;
                pipelineSet_ = false; // a pipeline of an earlier pass is not set in this one
                ++stats_.renderPasses;
                stats_.lastClearColor = desc.clearColor;
                LENS_LOG_END(trace, "NullCommandList::beginRendering");
            }

            void beginRendering(Rhi::RenderTexture& target, const RenderingDesc& desc) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::beginRendering", target, desc);
                if (rendering_) throw std::logic_error("beginRendering called twice");
                const auto* texture = dynamic_cast<const NullRenderTexture*>(&target);
                if (texture == nullptr) throw std::invalid_argument("A render texture from a different backend");
                if (texture->isCube()) throw std::invalid_argument("A cube texture is drawn into one face and mip level at a time");
                (void)desc;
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
                LENS_LOG_END(trace, "NullCommandList::beginRendering");
            }

            void beginRendering(Rhi::RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::beginRendering", target, face, mip, desc);
                const auto* texture = dynamic_cast<const NullRenderTexture*>(&target);
                if (texture == nullptr) throw std::invalid_argument("A render texture from a different backend");
                if (!texture->isCube()) {
                    if (face != 0 || mip != 0) throw std::invalid_argument("Only a cube texture has faces and mip levels");
                    beginRendering(target, desc);
                    LENS_RETURN_VOID(trace, "NullCommandList::beginRendering");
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
                LENS_LOG_END(trace, "NullCommandList::beginRendering");
            }

            void endRendering() override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::endRendering");
                if (!rendering_) throw std::logic_error("endRendering without beginRendering");
                rendering_ = false;
                if (passState_) {
                    passState_->beingDrawn = false;
                    passState_->drawn[passPart_] = true; // readable by the passes that follow, once every part is
                    passState_.reset();
                }
                passTexture_ = nullptr;
                LENS_LOG_END(trace, "NullCommandList::endRendering");
            }

            void setPipeline(const Rhi::Pipeline& pipeline) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::setPipeline", pipeline);
                requireRendering("setPipeline");
                const auto* nullPipeline = dynamic_cast<const NullPipeline*>(&pipeline);
                if (nullPipeline == nullptr) throw std::invalid_argument("Pipeline from a different backend");
                if (nullPipeline->samples() != targetSamples_) {
                    throw std::logic_error("The pipeline was made for " + std::to_string(nullPipeline->samples()) +
                                           " samples but the target has " + std::to_string(targetSamples_));
                }
                if (passTexture_ != nullptr) {
                    if (nullPipeline->colorFormat() != passTexture_->colorFormat()) throw std::logic_error("The pipeline's colour format is not the render texture's");
                    if (nullPipeline->depthFormat() != passTexture_->depthFormat()) throw std::logic_error("The pipeline's depth format is not the render texture's");
                }
                pipelineSet_ = true;
                pipelineNeedsVertices_ = nullPipeline->needsVertices();
                ++stats_.pipelineBinds;
                LENS_LOG_END(trace, "NullCommandList::setPipeline");
            }

            void setBindGroup(uint32_t, const Rhi::BindGroup& group) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::setBindGroup", group);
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
                LENS_LOG_END(trace, "NullCommandList::setBindGroup");
            }

            void pushConstants(const void*, uint32_t size) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::pushConstants", size);
                requireRendering("pushConstants");
                if (!pipelineSet_) throw std::logic_error("pushConstants before setPipeline");
                stats_.pushConstantBytes += size;
                LENS_LOG_END(trace, "NullCommandList::pushConstants");
            }

            void setVertexBuffer(const Rhi::Buffer&) override {
                LENS_LOG_BEGIN(trace, "NullCommandList::setVertexBuffer"); requireRendering("setVertexBuffer"); vertexBuffer_ = true;  LENS_LOG_END(trace, "NullCommandList::setVertexBuffer"); }
            void setIndexBuffer(const Rhi::Buffer&) override {
                LENS_LOG_BEGIN(trace, "NullCommandList::setIndexBuffer"); requireRendering("setIndexBuffer"); indexBuffer_ = true;  LENS_LOG_END(trace, "NullCommandList::setIndexBuffer"); }

            void draw(uint32_t vertexCount) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::draw", vertexCount);
                requireRendering("draw");
                if (!pipelineSet_) throw std::logic_error("draw before setPipeline");
                if (pipelineNeedsVertices_ && !vertexBuffer_) throw std::logic_error("draw without a vertex buffer");
                ++stats_.draws;
                ++stats_.unindexedDraws;
                stats_.vertices += vertexCount;
                LENS_LOG_END(trace, "NullCommandList::draw");
            }

            void drawIndexed(uint32_t indexCount) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::drawIndexed", indexCount);
                requireRendering("drawIndexed");
                if (!pipelineSet_) throw std::logic_error("drawIndexed before setPipeline");
                if (!vertexBuffer_ || !indexBuffer_) throw std::logic_error("drawIndexed without vertex and index buffers");
                ++stats_.draws;
                stats_.indices += indexCount;
                LENS_LOG_END(trace, "NullCommandList::drawIndexed");
            }

        private:
            void requireRendering(const char* what) const
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::requireRendering", what);
                if (!rendering_) throw std::logic_error(std::string(what) + " outside beginRendering/endRendering");
                LENS_LOG_END(trace, "NullCommandList::requireRendering");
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
            bool vertexBuffer_{false};
            bool indexBuffer_{false};
        };

        // Serves as window target and as offscreen target.
        void requireSupportedSamples(uint32_t samples)
        {
            LENS_LOG_BEGIN(debug, "requireSupportedSamples", samples);
            if (samples != 1 && samples != 2 && samples != 4 && samples != 8) {
                throw std::invalid_argument("The sample count must be 1, 2, 4 or 8 (got " + std::to_string(samples) + ")");
            }
            LENS_LOG_END(debug, "requireSupportedSamples");
        }

        class NullTarget final : public Rhi::OffscreenTarget {
        public:
            NullTarget(NullStats& stats, Extent extent, std::function<Extent()> sizeSource) :
                stats_(stats), extent_(extent), sizeSource_(std::move(sizeSource)), commandList_(stats)
            {
                LENS_LOG_BEGIN(debug, "NullTarget::NullTarget", stats, extent, sizeSource);
                ++stats_.targets;
                LENS_LOG_END(debug, "NullTarget::NullTarget");
            }

            [[nodiscard]] const std::vector<GpuTiming>& gpuTimings() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::gpuTimings"); { LENS_LOG_END(debug, "NullTarget::gpuTimings", timings_); return timings_; } }
            [[nodiscard]] Extent extent() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::extent"); { LENS_LOG_END(debug, "NullTarget::extent", extent_); return extent_; } }
            [[nodiscard]] Format colorFormat() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::colorFormat"); { LENS_LOG_END(debug, "NullTarget::colorFormat", Format::Rgba8Srgb); return Format::Rgba8Srgb; } }
            [[nodiscard]] Format depthFormat() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::depthFormat"); { LENS_LOG_END(debug, "NullTarget::depthFormat", Format::Depth32Float); return Format::Depth32Float; } }
            [[nodiscard]] uint32_t framesInFlight() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::framesInFlight"); { LENS_LOG_END(debug, "NullTarget::framesInFlight", framesInFlight_); return framesInFlight_; } }
            // The null backend accepts every pacing mode, so tests can exercise all of them.
            [[nodiscard]] uint32_t supportedVsyncModes() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::supportedVsyncModes");
                LENS_RETURN(debug, "NullTarget::supportedVsyncModes", vsyncBit(VsyncMode::Off) | vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::LowLatency));
            }
            [[nodiscard]] VsyncMode vsync() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::vsync"); { LENS_LOG_END(debug, "NullTarget::vsync", vsync_); return vsync_; } }
            void setVsync(VsyncMode mode) override {
                LENS_LOG_BEGIN(debug, "NullTarget::setVsync", mode); vsync_ = mode;  LENS_LOG_END(debug, "NullTarget::setVsync"); }
            [[nodiscard]] uint32_t frameIndex() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::frameIndex"); { LENS_LOG_END(debug, "NullTarget::frameIndex", frameIndex_); return frameIndex_; } }

            [[nodiscard]] Rhi::CommandList* beginFrame() override
            {
                LENS_LOG_BEGIN(debug, "NullTarget::beginFrame");
                if (frameOpen_) throw std::logic_error("beginFrame called twice without endFrame");
                if (sizeSource_) {
                    const Extent size = sizeSource_();
                    if (size.width == 0 || size.height == 0) { LENS_LOG_END(debug, "NullTarget::beginFrame", nullptr); return nullptr; } // minimized: skip the frame
                    extent_ = size;
                }
                frameOpen_ = true;
                commandList_.begin();
                LENS_RETURN(debug, "NullTarget::beginFrame", &commandList_);
            }

            void endFrame() override
            {
                LENS_LOG_BEGIN(debug, "NullTarget::endFrame");
                if (!frameOpen_) LENS_RETURN_VOID(debug, "NullTarget::endFrame");
                if (commandList_.isRendering()) throw std::logic_error("endFrame while still rendering");
                if (commandList_.openRegions() != 0) throw std::logic_error("endFrame with a region that was not ended");
                frameOpen_ = false;
                // The null backend does no GPU work, so every region took no time; the names are what tests look at.
                timings_.clear();
                for (const std::string& name : commandList_.regions()) timings_.push_back({name, 0.0});
                ++stats_.frames;
                frameIndex_ = (frameIndex_ + 1) % framesInFlight_;
                LENS_LOG_END(debug, "NullTarget::endFrame");
            }

            // The null backend "renders" only the clear colour.
            [[nodiscard]] ImageData readback() override
            {
                LENS_LOG_BEGIN(debug, "NullTarget::readback");
                ImageData image{extent_.width, extent_.height, {}};
                image.pixels.resize(static_cast<size_t>(extent_.width) * extent_.height * 4);
                for (size_t i = 0; i < image.pixels.size(); i += 4) {
                    for (size_t c = 0; c < 4; ++c) {
                        image.pixels[i + c] = static_cast<uint8_t>(std::clamp(stats_.lastClearColor[c], 0.0f, 1.0f) * 255.0f + 0.5f);
                    }
                }
                { LENS_LOG_END(debug, "NullTarget::readback", image); return image; }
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
        LENS_LOG_BEGIN(debug, "NullDevice::createBuffer", desc, initialData);
        ++stats_.buffers;
        LENS_RETURN(debug, "NullDevice::createBuffer", std::make_unique<NullBuffer>(desc, initialData, stats_.bytesInUse));
    }

    std::unique_ptr<Rhi::Texture> NullDevice::createTexture(const TextureDesc& desc, const void* pixels)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createTexture", desc, pixels);
        if (pixels == nullptr) throw std::invalid_argument("createTexture needs pixels");
        if (desc.width == 0 || desc.height == 0) throw std::invalid_argument("createTexture needs a size");
        const uint32_t fullChain = fullMipChain(desc.width, desc.height);
        if (desc.mipLevels > fullChain) throw std::invalid_argument("A texture cannot have more mip levels than a full chain");
        if (desc.sampler.anisotropy < 1.0f) throw std::invalid_argument("Anisotropy is at least 1 (1 means off)");
        const uint32_t mipLevels = desc.mipLevels == 0 ? fullChain : desc.mipLevels;
        ++stats_.textures;
        stats_.textureMipLevels += mipLevels;
        LENS_RETURN(debug, "NullDevice::createTexture", std::make_unique<NullTexture>(Extent{desc.width, desc.height}, mipLevels, stats_.bytesInUse));
    }

    std::unique_ptr<Rhi::RenderTexture> NullDevice::createRenderTexture(const RenderTextureDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createRenderTexture", desc);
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
        if (desc.cube) {
            if (depthOnly || desc.depthFormat != Format::Undefined || desc.samples != 1) throw std::invalid_argument("A cube texture needs a colour format, one sample and no depth");
            if (desc.extent.width != desc.extent.height) throw std::invalid_argument("The faces of a cube texture are square");
        }
        if (desc.mipLevels == 0 || desc.mipLevels > fullMipChain(desc.extent.width, desc.extent.height)) {
            throw std::invalid_argument("A render texture cannot have more mip levels than a full chain");
        }
        if (desc.mipLevels > 1 && !desc.cube) throw std::invalid_argument("Only a cube texture has mip levels");
        ++stats_.renderTextures;
        LENS_RETURN(debug, "NullDevice::createRenderTexture", std::make_unique<NullRenderTexture>(desc, stats_.bytesInUse));
    }

    void NullDevice::setAnisotropyCeiling(float ceiling)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::setAnisotropyCeiling", ceiling);
        if (ceiling < 1.0f) throw std::invalid_argument("The anisotropy ceiling is at least 1 (1 means off)");
        stats_.anisotropyCeiling = ceiling;
        ++stats_.anisotropyChanges;
        LENS_LOG_END(debug, "NullDevice::setAnisotropyCeiling");
    }

    std::unique_ptr<Rhi::BindGroupLayout> NullDevice::createBindGroupLayout(const BindGroupLayoutDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createBindGroupLayout", desc);
        ++stats_.bindGroupLayouts;
        LENS_RETURN(debug, "NullDevice::createBindGroupLayout", std::make_unique<NullBindGroupLayout>(desc));
    }

    std::unique_ptr<Rhi::BindGroup> NullDevice::createBindGroup(
            const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createBindGroup", layout, entries);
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
            if (const auto* renderTexture = dynamic_cast<const NullRenderTexture*>(entry.texture)) renderTextures.push_back(renderTexture->state());
        }
        LENS_RETURN(debug, "NullDevice::createBindGroup", std::make_unique<NullBindGroup>(std::move(renderTextures)));
    }

    std::unique_ptr<Rhi::Pipeline> NullDevice::createPipeline(const PipelineDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createPipeline", desc);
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
        if (desc.blend == BlendMode::Alpha) ++stats_.blendedPipelines;
        LENS_RETURN(debug, "NullDevice::createPipeline", std::make_unique<NullPipeline>(desc.samples, desc.colorFormat, desc.depthFormat, !desc.vertexLayout.none));
    }

    std::unique_ptr<Rhi::RenderTarget> NullDevice::createWindowTarget(const Rhi::NativeWindow& window)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createWindowTarget", window);
        const Extent initial = window.framebufferSize ? window.framebufferSize() : Extent{1280, 720};
        LENS_RETURN(debug, "NullDevice::createWindowTarget", std::make_unique<NullTarget>(stats_, initial, window.framebufferSize));
    }

    std::unique_ptr<OffscreenTarget> NullDevice::createOffscreenTarget(Extent extent)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createOffscreenTarget", extent);
        LENS_RETURN(debug, "NullDevice::createOffscreenTarget", std::make_unique<NullTarget>(stats_, extent, nullptr));
    }

    std::unique_ptr<Rhi::Device> createNullDevice(const Rhi::DeviceDesc&)
    {
        LENS_LOG_BEGIN(info, "createNullDevice");
        LENS_RETURN(info, "createNullDevice", std::make_unique<NullDevice>());
    }

} // Lens::Rhi::Null
