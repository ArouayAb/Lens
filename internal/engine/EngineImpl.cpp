#include "engine/EngineImpl.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <stdexcept>
#include "platform/ImageIO.hpp"
#include "platform/KeyNames.hpp"
#include "platform/ProcessInfo.hpp"
#include "engine/SettingsImpl.hpp"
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

        double millisecondsSince(std::chrono::steady_clock::time_point start)
        {
            LENS_LOG_BEGIN(debug, "millisecondsSince", start);
            LENS_RETURN(debug, "millisecondsSince", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }

    } // namespace

    EngineImpl::EngineImpl(const EngineConfig& config) : EngineImpl(bootstrap(config))
    {
        LENS_LOG_BEGIN(info, "EngineImpl::EngineImpl", config);
        LENS_LOG_END(info, "EngineImpl::EngineImpl");
    }

    EngineImpl::EngineImpl(Subsystems&& parts) :
        backend_(parts.backend),
        gpuName_(parts.device->name()),
        settingsFile_(std::move(parts.settingsFile)),
        input_(std::move(parts.input)),
        window_(std::move(parts.window)),
        device_(std::move(parts.device)),
        target_(std::move(parts.target)),
        settings_(std::move(parts.settings)),
        assets_(std::move(parts.assets)),
        entityTypes_(std::move(parts.entityTypes)),
        scene_(std::move(parts.scene)),
        renderer_(std::move(parts.renderer)),
        stats_(std::move(parts.stats)),
        tools_(std::move(parts.tools)),
        frame_(std::move(parts.frame))
    {
        LENS_LOG_BEGIN(info, "EngineImpl::EngineImpl", backend_);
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
        tools_->setControlHints(hints, count, settings_->current().developer);
        LENS_LOG_END(debug, "EngineImpl::setControlHints");
    }

    ApplyResult EngineImpl::applySettings(const EngineSettings& wanted)
    {
        LENS_LOG_BEGIN(info, "EngineImpl::applySettings", wanted);
        ApplyResult result;
        result.applied = guarded(false, [&] {
            result = settings_->apply(wanted);
            tools_->refresh(settings_->current().developer);
            return true;
        });
        { LENS_LOG_END(info, "EngineImpl::applySettings", result); return result; }
    }

    bool EngineImpl::saveSettings()
    {
        LENS_LOG_BEGIN(info, "EngineImpl::saveSettings");
        LENS_RETURN(info, "EngineImpl::saveSettings", guarded(false, [&] {
            if (settingsFile_.empty()) throw std::runtime_error("saveSettings: there is no settings file (EngineConfig::settingsFile)");
            saveSettingsFile(settingsFile_, settings_->current());
            return true;
        }));
    }

    ApplyResult EngineImpl::loadSettings()
    {
        LENS_LOG_BEGIN(info, "EngineImpl::loadSettings");
        ApplyResult result;
        result.applied = guarded(false, [&] {
            if (settingsFile_.empty()) throw std::runtime_error("loadSettings: there is no settings file (EngineConfig::settingsFile)");
            EngineSettings loaded = settings_->current(); // what the file leaves out stays as it is
            loadSettingsFile(settingsFile_, loaded);
            result = settings_->apply(loaded);
            tools_->refresh(settings_->current().developer);
            return true;
        });
        { LENS_LOG_END(info, "EngineImpl::loadSettings", result); return result; }
    }

    bool EngineImpl::beginFrame()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::beginFrame");
        const bool collect = settings_->current().developer.collectStats;
        auto stageStart = std::chrono::steady_clock::now();

        if (window_) {
            window_->pollEvents();
            if (window_->closeRequested()) frame_->requestQuit();
            // The player can change the mode without us (the green button on macOS, the system's own shortcuts): the setting follows the window.
            if (window_->mode() != settings_->current().graphics.windowMode) settings_->adoptWindowMode(window_->mode());
        }
        if (frame_->quitRequested()) { LENS_LOG_END(trace, "EngineImpl::beginFrame", false); return false; }

        // The overlay key: the one key the engine reads for itself, and only while the developer tools are enabled.
        if (tools_->overlayKeyPressed(settings_->current().developer, *input_)) settings_->toggleOverlay();
        if (collect) stats_->setEventsTime(millisecondsSince(stageStart));

        frame_->advance();
        if (collect && frame_->frameCount() > 0) {
            stats_->addFrameTime(frame_->deltaTime() * 1000.0); // the first frame has no predecessor
        }
        tools_->frameStarted(frame_->deltaTime(), settings_->current().developer);

        stageStart = std::chrono::steady_clock::now();
        guardedVoid([&] { updateEntities(*scene_, *assets_, *input_, frame_->deltaTime(), frame_->time()); });
        if (collect) stats_->setEntitiesTime(millisecondsSince(stageStart));
        { LENS_LOG_END(trace, "EngineImpl::beginFrame", true); return true; }
    }

    void EngineImpl::endFrame()
    {
        LENS_LOG_BEGIN(trace, "EngineImpl::endFrame");
        const DeveloperSettings& developer = settings_->current().developer;
        DebugDrawImpl& debugShapes = tools_->debug();
        FrameFigures figures;
        guardedVoid([&] {
            if (renderer_) figures.drawn = renderer_->drawFrame(*scene_, tools_->overlayFrame(developer), debugShapes.enabled() ? &debugShapes.vertices() : nullptr);
        });
        input_->newFrame();
        tools_->frameFinished();
        frame_->finishFrame();

        if (developer.collectStats) {
            figures.target = target_.get();
            figures.entities = static_cast<uint32_t>(scene_->entityCount());
            figures.meshes = static_cast<uint32_t>(assets_->meshCount());
            figures.materials = static_cast<uint32_t>(assets_->materialCount());
            figures.meshBytes = assets_->meshBytes();
            figures.textureBytes = assets_->textureBytes();
        }
        stats_->frameFinished(developer.collectStats, figures);
        LENS_LOG_END(trace, "EngineImpl::endFrame");
    }

    bool EngineImpl::registerEntity(const char* name, EntityFactory factory, void* userData)
    {
        LENS_LOG_BEGIN(debug, "EngineImpl::registerEntity", name, factory, userData);
        LENS_RETURN(debug, "EngineImpl::registerEntity", guarded(false, [&] {
            if (name == nullptr || *name == '\0' || factory == nullptr) throw std::invalid_argument("registerEntity needs a name and a factory");
            entityTypes_->add(name, factory, userData);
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
            auto target = device_->createOffscreenTarget({static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)});
            ImageData image;
            {
                Renderer renderer(*device_, *target, *assets_, static_cast<uint32_t>(settings_->current().graphics.msaa));
                renderer.setExposure(settings_->current().graphics.exposure); // a picture looks like the window
                renderer.setToneMapper(settings_->current().graphics.toneMapper);
                renderer.setHdr(settings_->current().graphics.hdr);
                renderer.setShadowQuality(settings_->current().graphics.shadows);
                renderer.setEnvironmentLighting(settings_->current().graphics.environment);
                renderer.drawFrame(*scene_, tools_->overlayFrame(settings_->current().developer), tools_->debug().enabled() ? &tools_->debug().vertices() : nullptr);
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
