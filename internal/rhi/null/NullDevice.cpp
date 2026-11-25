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

        class NullBindGroup final : public Rhi::BindGroup {};
        class NullPipeline final : public Rhi::Pipeline {
        public:
            explicit NullPipeline(uint32_t samples) : samples_(samples) {
                LENS_LOG_BEGIN(debug, "NullPipeline::NullPipeline", samples);
                LENS_LOG_END(debug, "NullPipeline::NullPipeline");
            }
            [[nodiscard]] uint32_t samples() const noexcept {
                LENS_LOG_BEGIN(debug, "NullPipeline::samples"); { LENS_LOG_END(debug, "NullPipeline::samples", samples_); return samples_; } }

        private:
            uint32_t samples_;
        };

        class NullCommandList final : public Rhi::CommandList {
        public:
            explicit NullCommandList(NullStats& stats) : stats_(stats) {
                LENS_LOG_BEGIN(trace, "NullCommandList::NullCommandList", stats);
                LENS_LOG_END(trace, "NullCommandList::NullCommandList");
            }

            // `samples` is the sample count of the target being drawn into; pipelines must match it.
            void begin(uint32_t samples)
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::begin", samples);
                targetSamples_ = samples;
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
                ++stats_.renderPasses;
                stats_.lastClearColor = desc.clearColor;
                LENS_LOG_END(trace, "NullCommandList::beginRendering");
            }

            void endRendering() override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::endRendering");
                if (!rendering_) throw std::logic_error("endRendering without beginRendering");
                rendering_ = false;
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
                pipelineSet_ = true;
                ++stats_.pipelineBinds;
                LENS_LOG_END(trace, "NullCommandList::setPipeline");
            }

            void setBindGroup(uint32_t, const Rhi::BindGroup&) override
            {
                LENS_LOG_BEGIN(trace, "NullCommandList::setBindGroup");
                requireRendering("setBindGroup");
                if (!pipelineSet_) throw std::logic_error("setBindGroup before setPipeline");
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
                if (!vertexBuffer_) throw std::logic_error("draw without a vertex buffer");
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
            uint32_t targetSamples_{1};
            int openRegions_{0};
            std::vector<std::string> regions_;
            bool rendering_{false};
            bool pipelineSet_{false};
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
            NullTarget(NullStats& stats, Extent extent, std::function<Extent()> sizeSource, uint32_t samples) :
                stats_(stats), extent_(extent), sizeSource_(std::move(sizeSource)), commandList_(stats), samples_(samples)
            {
                LENS_LOG_BEGIN(debug, "NullTarget::NullTarget", stats, extent, sizeSource, samples);
                ++stats_.targets;
                LENS_LOG_END(debug, "NullTarget::NullTarget");
            }

            [[nodiscard]] const std::vector<GpuTiming>& gpuTimings() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::gpuTimings"); { LENS_LOG_END(debug, "NullTarget::gpuTimings", timings_); return timings_; } }
            [[nodiscard]] uint32_t samples() const override {
                LENS_LOG_BEGIN(debug, "NullTarget::samples"); { LENS_LOG_END(debug, "NullTarget::samples", samples_); return samples_; } }
            void setSamples(uint32_t samples) override
            {
                LENS_LOG_BEGIN(debug, "NullTarget::setSamples", samples);
                requireSupportedSamples(samples);
                samples_ = samples;
                LENS_LOG_END(debug, "NullTarget::setSamples");
            }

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
                stats_.lastTargetSamples = samples_;
                commandList_.begin(samples_);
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
            uint32_t samples_{1};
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
        LENS_RETURN(debug, "NullDevice::createBindGroup", std::make_unique<NullBindGroup>());
    }

    std::unique_ptr<Rhi::Pipeline> NullDevice::createPipeline(const PipelineDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createPipeline", desc);
        if (desc.shader.empty()) throw std::invalid_argument("A pipeline needs a shader name");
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
        LENS_RETURN(debug, "NullDevice::createPipeline", std::make_unique<NullPipeline>(desc.samples));
    }

    std::unique_ptr<Rhi::RenderTarget> NullDevice::createWindowTarget(const Rhi::NativeWindow& window)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createWindowTarget", window);
        const Extent initial = window.framebufferSize ? window.framebufferSize() : Extent{1280, 720};
        LENS_RETURN(debug, "NullDevice::createWindowTarget", std::make_unique<NullTarget>(stats_, initial, window.framebufferSize, 1));
    }

    std::unique_ptr<OffscreenTarget> NullDevice::createOffscreenTarget(Extent extent, uint32_t samples)
    {
        LENS_LOG_BEGIN(debug, "NullDevice::createOffscreenTarget", extent, samples);
        requireSupportedSamples(samples);
        LENS_RETURN(debug, "NullDevice::createOffscreenTarget", std::make_unique<NullTarget>(stats_, extent, nullptr, samples));
    }

    std::unique_ptr<Rhi::Device> createNullDevice(const Rhi::DeviceDesc&)
    {
        LENS_LOG_BEGIN(info, "createNullDevice");
        LENS_RETURN(info, "createNullDevice", std::make_unique<NullDevice>());
    }

} // Lens::Rhi::Null
