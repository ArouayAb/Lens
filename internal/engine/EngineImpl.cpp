#include "engine/EngineImpl.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
#include <stdexcept>
#include "backends/DeviceFactory.hpp"
#include "engine/SettingsImpl.hpp"
#include "platform/ImageIO.hpp"
#include "platform/KeyNames.hpp"
#include "platform/ProcessInfo.hpp"
#include "util/Errors.hpp"

namespace Lens {

    Engine* createEngine(const EngineConfig& config)
    {
        LENS_LOG_BEGIN(info, "createEngine", config);
        LENS_RETURN(info, "createEngine", Internal::guarded<Engine*>(nullptr, [&]() -> Engine* { return new Internal::EngineImpl(config); }));
    }

} // Lens

namespace Lens::Internal {

    namespace {

        // The public and the rendering-interface enums have the same order; the mapping is written out anyway, so a change in
        // one of them cannot silently change the meaning.
        Rhi::VsyncMode toRhi(VsyncMode mode)
        {
            LENS_LOG_BEGIN(debug, "toRhi", mode);
            switch (mode) {
                case VsyncMode::Off: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::Off); return Rhi::VsyncMode::Off; }
                case VsyncMode::On: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::On); return Rhi::VsyncMode::On; }
                case VsyncMode::LowLatency: { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::LowLatency); return Rhi::VsyncMode::LowLatency; }
            }
            { LENS_LOG_END(debug, "toRhi", Rhi::VsyncMode::On); return Rhi::VsyncMode::On; }
        }

        uint32_t fromRhiModes(uint32_t rhiModes)
        {
            LENS_LOG_BEGIN(debug, "fromRhiModes", rhiModes);
            uint32_t modes = 0;
            if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::Off)) modes |= 1u << static_cast<uint32_t>(VsyncMode::Off);
            if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::On)) modes |= 1u << static_cast<uint32_t>(VsyncMode::On);
            if (rhiModes & Rhi::vsyncBit(Rhi::VsyncMode::LowLatency)) modes |= 1u << static_cast<uint32_t>(VsyncMode::LowLatency);
            { LENS_LOG_END(debug, "fromRhiModes", modes); return modes; }
        }

        double millisecondsSince(std::chrono::steady_clock::time_point start)
        {
            LENS_LOG_BEGIN(debug, "millisecondsSince", start);
            LENS_RETURN(debug, "millisecondsSince", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }

    } // namespace

    EngineImpl::EngineImpl(const EngineConfig& config) :
        title_(config.title != nullptr ? config.title : "Lens"),
        showFrameRate_(config.showFrameRate),
        useFixedTime_(config.useFixedTime),
        fixedTime_(config.fixedTime),
        settings_(config.settings)
    {
        LENS_LOG_BEGIN(info, "EngineImpl::EngineImpl", config);
        if (!config.headless) {
            const SizeI size{std::clamp(settings_.graphics.windowSize.width, minimumWindowSide, maximumWindowSide),
                             std::clamp(settings_.graphics.windowSize.height, minimumWindowSide, maximumWindowSide)};
            window_ = std::make_unique<GlfwWindow>(WindowSettings{title_, size, config.resizable}, input_);
        }

        // What the graphics backend needs to know about the window.
        Rhi::NativeWindow native;
        if (window_) {
            native.handle = window_->handle();
            GlfwWindow* window = window_.get();
            native.framebufferSize = [window]() {
                const SizeI size = window->framebufferSize();
                return Rhi::Extent{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
            };
        }
        const Rhi::DeviceDesc deviceDesc{window_ ? &native : nullptr, config.validation};

        switch (config.backend) {
            case Backend::Null:
                device_ = Backends::createDevice(Rhi::BackendKind::Null, deviceDesc);
                backend_ = Backend::Null;
                break;
            case Backend::Vulkan:
                device_ = Backends::createDevice(Rhi::BackendKind::Vulkan, deviceDesc);
                backend_ = Backend::Vulkan;
                break;
            case Backend::Auto:
                try {
                    device_ = Backends::createDevice(Rhi::BackendKind::Vulkan, deviceDesc);
                    backend_ = Backend::Vulkan;
                } catch (const std::exception& error) {
                    std::clog << "Lens: Vulkan is not available (" << error.what() << "); drawing is disabled (null backend)\n";
                    device_ = Backends::createDevice(Rhi::BackendKind::Null, deviceDesc);
                    backend_ = Backend::Null;
                }
                break;
        }
        gpuName_ = device_->name();
        overlayInfo_.version = version();
        overlayInfo_.gpu = gpuName_;
        overlayInfo_.backend = backend_ == Backend::Vulkan ? "VULKAN" : "NULL";
        overlayInfo_.vsync = "ON";

        // The anisotropy ceiling goes in before any texture exists, so the first materials are made with it.
        capabilities_.maxAnisotropy = std::max(device_->maxAnisotropy(), 1.0f);
        capabilities_.msaaSamples = device_->sampleCounts();
        settings_.graphics.anisotropy = std::isnan(settings_.graphics.anisotropy)
                                                ? 1.0f
                                                : std::clamp(settings_.graphics.anisotropy, 1.0f, capabilities_.maxAnisotropy);
        device_->setAnisotropyCeiling(settings_.graphics.anisotropy);

        assets_ = std::make_unique<AssetsImpl>(*device_);
        registerBuiltinScripts(scripts_);
        scene_ = std::make_unique<SceneImpl>(*assets_, scripts_);

        if (window_) {
            target_ = device_->createWindowTarget(native);
            renderer_ = std::make_unique<Renderer>(*device_, *target_, *assets_);
        }

        // What this machine supports, and the settings limited to it.
        capabilities_.vsyncModes = target_ ? fromRhiModes(target_->supportedVsyncModes()) : (1u << static_cast<uint32_t>(VsyncMode::On));
        capabilities_.windowModes = window_ ? ((1u << static_cast<uint32_t>(WindowMode::Windowed)) |
                                               (1u << static_cast<uint32_t>(WindowMode::Borderless)))
                                            : 0u;
        // Fullscreen is exclusive fullscreen elsewhere. On macOS that would switch the display to a lower, non-Retina mode that the system
        // stretches to the panel, which blurs everything, so the window uses the system's own full screen there (see MacFullscreen).
        if (window_) capabilities_.windowModes |= 1u << static_cast<uint32_t>(WindowMode::Fullscreen);
        bool adjusted = false;
        settings_ = clampSettings(settings_, capabilities_, &adjusted);
        putIntoEffect(settings_);
        refreshControlTexts();
        LENS_LOG_END(info, "EngineImpl::EngineImpl");
    }

    EngineImpl::~EngineImpl()
    {
        LENS_LOG_BEGIN(info, "EngineImpl::~EngineImpl");
        // The GPU may still be working on the last frames; wait before the renderer's resources are destroyed.
        if (device_) device_->waitIdle();
        LENS_LOG_END(info, "EngineImpl::~EngineImpl");
    }

    void EngineImpl::setControlHints(const ControlHint* hints, size_t count)
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::setControlHints", hints, count);
        controlHints_.clear();
        if (hints != nullptr) {
            for (size_t i = 0; i < count; ++i) {
                controlHints_.push_back({hints[i].keys != nullptr ? hints[i].keys : "", hints[i].description != nullptr ? hints[i].description : ""});
            }
        }
        refreshControlTexts();
        LENS_LOG_END(debug, "EngineImpl::setControlHints");
    }

    void EngineImpl::refreshControlTexts()
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::refreshControlTexts");
        // Debug drawing is a developer tool too: it follows the master switch (and its own setting), and is dropped quickly when off.
        debug_.setEnabled(settings_.developer.enabled && settings_.developer.debugDraw);

        // Nothing of the developer tools is visible while they are off.
        std::vector<ControlHintEntry> entries;
        if (settings_.developer.enabled) {
            if (settings_.developer.overlayKey != Key::Count) {
                entries.push_back({keyName(settings_.developer.overlayKey), "overlay"});
            }
            entries.insert(entries.end(), controlHints_.begin(), controlHints_.end());
        }
        constexpr size_t overlayLineWidth = 46; // about as wide as the widest line of numbers
        overlayInfo_.controls = controlsLines(entries, overlayLineWidth);
        if (window_) {
            window_->setTitleSuffix(controlsTitleSuffix(entries));
        }
        LENS_LOG_END(debug, "EngineImpl::refreshControlTexts");
    }

    const OverlayFrame* EngineImpl::overlayFrame()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::overlayFrame");
        if (!settings_.developer.enabled || !settings_.developer.overlay) {
            { LENS_LOG_END(trace, "EngineImpl::overlayFrame", nullptr); return nullptr; }
        }
        const char* vsync = "ON";
        if (target_) {
            switch (target_->vsync()) {
                case Rhi::VsyncMode::Off: vsync = "OFF"; break;
                case Rhi::VsyncMode::On: vsync = "ON"; break;
                case Rhi::VsyncMode::LowLatency: vsync = "LOW LATENCY"; break;
            }
        }
        overlayInfo_.vsync = vsync;
        // The text is sized by the screen's pixel density, not by the size of the picture: the same on every screen and in every mode.
        // A picture without a window (renderToImage in a headless engine) has a density of 1.
        overlayFrame_ = {&stats_, &overlayInfo_, window_ ? window_->contentScale() : 1.0f, settings_.developer.overlayScale};
        LENS_RETURN(trace, "EngineImpl::overlayFrame", &overlayFrame_);
    }

    void EngineImpl::putIntoEffect(const EngineSettings& settings)
    {
        LENS_LOG_BEGIN(info, "EngineImpl::putIntoEffect", settings);
        if (target_) {
            target_->setVsync(toRhi(settings.graphics.vsync));
            target_->setSamples(static_cast<uint32_t>(settings.graphics.msaa));
        }
        if (window_) {
            window_->setMode(settings.graphics.windowMode);
            if (settings.graphics.windowMode == WindowMode::Windowed) {
                window_->resize(settings.graphics.windowSize);
            }
        }
        LENS_LOG_END(info, "EngineImpl::putIntoEffect");
    }

    ApplyResult EngineImpl::applySettings(const EngineSettings& wanted)
    {
        LENS_LOG_BEGIN(info, "EngineImpl::applySettings", wanted);
        ApplyResult result;
        const bool ok = guarded(false, [&] {
            const EngineSettings limited = clampSettings(wanted, capabilities_, &result.adjusted);
            const GraphicsSettings& before = settings_.graphics;
            const GraphicsSettings& after = limited.graphics;

            if (after.vsync != before.vsync && target_) {
                target_->setVsync(toRhi(after.vsync));
            }
            if (after.msaa != before.msaa && target_) {
                target_->setSamples(static_cast<uint32_t>(after.msaa)); // the images are made again at the start of the next frame
            }
            if (window_) {
                if (after.windowMode != before.windowMode) window_->setMode(after.windowMode);
                if (after.windowMode == WindowMode::Windowed && after.windowSize != before.windowSize) window_->resize(after.windowSize);
            }
            if (after.anisotropy != before.anisotropy) {
                device_->setAnisotropyCeiling(after.anisotropy); // waits for the GPU and rebuilds the samplers
            }
            settings_ = limited;
            refreshControlTexts();
            return true;
        });
        result.applied = ok;
        { LENS_LOG_END(info, "EngineImpl::applySettings", result); return result; }
    }

    bool EngineImpl::beginFrame()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::beginFrame");
        const bool collect = settings_.developer.collectStats;
        auto stageStart = std::chrono::steady_clock::now();

        if (window_) {
            window_->pollEvents();
            if (window_->closeRequested()) quit_ = true;
            // The player can change the mode without us (the green button on macOS, the system's own shortcuts): the setting follows the window.
            if (window_->mode() != settings_.graphics.windowMode) settings_.graphics.windowMode = window_->mode();
        }
        if (quit_) { LENS_LOG_END(trace, "EngineImpl::beginFrame", false); return false; }

        // The overlay key: the one key the engine reads for itself, and only while the developer tools are enabled.
        const Key overlayKey = settings_.developer.overlayKey;
        if (settings_.developer.enabled && overlayKey != Key::Count && input_.wasPressed(overlayKey)) {
            settings_.developer.overlay = !settings_.developer.overlay;
        }
        if (collect) stages_.events = millisecondsSince(stageStart);

        deltaTime_ = clock_.tick();
        time_ = useFixedTime_ ? fixedTime_ : clock_.elapsed();
        if (collect && frameCount_ > 0) {
            stats_.addFrameTime(deltaTime_ * 1000.0); // the first frame has no predecessor
        }

        // Show the frame rate in the title once per second.
        if (showFrameRate_ && window_) {
            ++framesThisSecond_;
            secondTimer_ += deltaTime_;
            if (secondTimer_ >= 1.0) {
                const double fps = static_cast<double>(framesThisSecond_) / secondTimer_;
                window_->setTitle(std::format("{} [{:.2f} ms - {:.0f} FPS]", title_, 1000.0 / fps, fps).c_str());
                framesThisSecond_ = 0;
                secondTimer_ = 0.0;
            }
        }

        stageStart = std::chrono::steady_clock::now();
        guardedVoid([&] { updateScripts(*scene_, *assets_, input_, deltaTime_, time_); });
        if (collect) stages_.scripts = millisecondsSince(stageStart);
        { LENS_LOG_END(trace, "EngineImpl::beginFrame", true); return true; }
    }

    void EngineImpl::endFrame()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::endFrame");
        RenderStats drawn;
        guardedVoid([&] {
            if (renderer_) drawn = renderer_->drawFrame(*scene_, overlayFrame(), debug_.enabled() ? &debug_.vertices() : nullptr);
        });
        input_.newFrame();
        debug_.clear(); // debug shapes last for one frame
        ++frameCount_;
        stats_.frameFinished();

        if (settings_.developer.collectStats) {
            stages_.acquire = drawn.acquireMs;
            stages_.record = drawn.recordMs;
            stages_.present = drawn.presentMs;
            stats_.setStages(stages_);
            stats_.setDrawn(drawn.drawCalls, drawn.triangles);
            if (target_) stats_.setGpuPasses(target_->gpuTimings());
            stats_.setCounts(static_cast<uint32_t>(scene_->entityCount()), static_cast<uint32_t>(assets_->meshCount()),
                             static_cast<uint32_t>(assets_->materialCount()));
            sampleSlowStats();
            // What the assets use is known exactly and costs nothing to read, so it is always current.
            memory_.meshBytes = assets_->meshBytes();
            memory_.textureBytes = assets_->textureBytes();
            stats_.setMemory(memory_);
        }
        LENS_LOG_END(trace, "EngineImpl::endFrame");
    }

    void EngineImpl::sampleSlowStats()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::sampleSlowStats");
        const auto now = std::chrono::steady_clock::now();
        const bool first = lastSlowSample_ == std::chrono::steady_clock::time_point{};
        const double wallSeconds = std::chrono::duration<double>(now - lastSlowSample_).count();
        if (!first && wallSeconds < 1.0) {
            LENS_RETURN_VOID(trace, "EngineImpl::sampleSlowStats");
        }

        const Rhi::MemoryUsage usage = device_->memoryUsage();
        memory_.gpuUsed = usage.used;
        memory_.gpuBudget = usage.budget;
        memory_.process = processMemoryBytes();

        const double cpuSeconds = processCpuSeconds();
        stats_.setCpuLoad(first ? 0.0 : (cpuSeconds - lastCpuSeconds_) / wallSeconds);
        lastCpuSeconds_ = cpuSeconds;
        lastSlowSample_ = now;
        LENS_LOG_END(trace, "EngineImpl::sampleSlowStats");
    }

    bool EngineImpl::registerScript(const char* name, ScriptFactory factory, void* userData)
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::registerScript", name, factory, userData);
        LENS_RETURN(debug, "EngineImpl::registerScript", guarded(false, [&] {
            if (name == nullptr || *name == '\0' || factory == nullptr) throw std::invalid_argument("registerScript needs a name and a factory");
            scripts_.add(name, factory, userData);
            return true;
        }));
    }

    bool EngineImpl::renderToImage(SizeI size, uint8_t* rgba, size_t capacity)
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::renderToImage", size, rgba, capacity);
        LENS_RETURN(debug, "EngineImpl::renderToImage", guarded(false, [&] {
            if (size.width <= 0 || size.height <= 0) throw std::invalid_argument("renderToImage needs a size");
            const size_t bytes = static_cast<size_t>(size.width) * static_cast<size_t>(size.height) * 4;
            if (rgba == nullptr || capacity < bytes) throw std::invalid_argument("renderToImage: the buffer is too small");

            // Pictures made without a window use the anti-aliasing setting too, so a screenshot looks like the window.
            auto target = device_->createOffscreenTarget({static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)},
                                                         static_cast<uint32_t>(settings_.graphics.msaa));
            ImageData image;
            {
                Renderer renderer(*device_, *target, *assets_);
                renderer.drawFrame(*scene_, overlayFrame(), debug_.enabled() ? &debug_.vertices() : nullptr);
                // readback() waits for the GPU, so the renderer's resources are not destroyed while still in use.
                image = target->readback();
            }
            std::copy(image.pixels.begin(), image.pixels.end(), rgba);
            return true;
        }));
    }

    bool EngineImpl::renderToFile(SizeI size, const char* pngPath)
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::renderToFile", size, pngPath);
        LENS_RETURN(debug, "EngineImpl::renderToFile", guarded(false, [&] {
            if (pngPath == nullptr) throw std::invalid_argument("renderToFile needs a path");
            std::vector<uint8_t> pixels(static_cast<size_t>(std::max(size.width, 0)) * static_cast<size_t>(std::max(size.height, 0)) * 4);
            if (!renderToImage(size, pixels.data(), pixels.size())) throw std::runtime_error("rendering failed");
            ImageData image{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height), std::move(pixels)};
            saveImage(pngPath, image);
            return true;
        }));
    }

} // Lens::Internal
