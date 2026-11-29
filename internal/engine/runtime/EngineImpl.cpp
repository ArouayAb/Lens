#include "engine/runtime/EngineImpl.hpp"
#include "engine/frame/TaaMath.hpp"
#include "util/diagnostics/Log.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include "engine/physics/PhysicsDebug.hpp"
#include "engine/render/ProbeBaker.hpp"
#include "engine/lighting/ProbeMath.hpp"
#include "platform/files/ImageIO.hpp"
#include "platform/input/KeyNames.hpp"
#include "platform/system/ProcessInfo.hpp"
#include "engine/settings/SettingsImpl.hpp"
#include "util/diagnostics/AllocationCounter.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/threading/Threads.hpp"
#include "util/files/Pixels.hpp"

namespace Lens {

    Engine* createEngine(const EngineConfig& config)
    {
        return Internal::guarded<Engine*>(nullptr, [&]() -> Engine* { return new Internal::EngineImpl(config); });
    }

} // Lens

namespace Lens::Internal {

    namespace {

        // The most time a frame spends making what the background loads have decoded (the upload to the GPU of textures, meshes and materials). A model made of many pieces takes several frames.
        constexpr double loadBudgetMilliseconds = 2.0;

        double millisecondsSince(std::chrono::steady_clock::time_point start)
        {
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        }

    } // namespace

    EngineImpl::EngineImpl(const EngineConfig& config) : EngineImpl(bootstrap(config))
    {
        startInspection(config.inspect);
    }

    void EngineImpl::startInspection(const InspectConfig& config)
    {
        if (config.socket == nullptr || config.socket[0] == '\0') return;
#if LENS_INSPECT
        sessionHost_ = std::make_unique<ZoomSessionAdapter>(*frame_, *scene_, *bodies_, window_.get(), *telemetry_);
        frameHost_ = std::make_unique<ZoomFrameAdapter>(*this, window_.get(), config.goldenDirectory != nullptr && config.goldenDirectory[0] != '\0' ? config.goldenDirectory : "goldens");
        Zoom::InspectorConfig inspector;
        inspector.socketPath = config.socket;
        inspector.waitAtStart = config.waitAtStart;
        inspector.connection.engine = {version(), backend_ == Backend::Vulkan ? "vulkan" : "null", gpuName_,
#ifdef NDEBUG
                                       "release",
#else
                                       "debug",
#endif
                                       {}}; // the modes: the inspector asks the session adapter and fills them in
        traceHost_ = std::make_unique<ZoomTraceAdapter>(*telemetry_);
        thumbnailHost_ = std::make_unique<ZoomThumbnailAdapter>(*thumbnails_, *telemetry_, backend_);
        const auto pictureSize = [this]() -> std::pair<uint32_t, uint32_t> {
            const Zoom::Size size = frameHost_->defaultSize(); // the window's, or the fixed one without a window
            return {size.width, size.height};
        };
        worldHost_ = std::make_unique<ZoomWorldAdapter>(*scene_, *assets_, *entityTypes_, sessionCamera_, pictureSize, config.sceneDirectory != nullptr && config.sceneDirectory[0] != '\0' ? config.sceneDirectory : "scenes");
        if (renderer_) renderer_->setSessionCamera(&sessionCamera_);
        inspector_ = std::make_unique<Zoom::Inspector>(std::move(inspector), *sessionHost_, Zoom::InspectorHosts{frameHost_.get(), traceHost_.get(), thumbnailHost_.get(), worldHost_.get()});
#if LENS_LOGGING
        // The warnings and errors of the log are told to the inspector, whatever thread writes them, to be read as events and as the warnings of the answers (the tap keeps the event log alive).
        const std::shared_ptr<Zoom::EventLog> events = inspector_->eventLog();
        const auto started = std::chrono::steady_clock::now();
        Log::setTap(
            [events, started](Log::Level level, std::string_view text) {
                events->logLine(level == Log::Level::error ? "error" : "warn", std::string(text), std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
            },
            Log::Level::warn);
#endif
        LENS_LOG(info, "Inspection server listening on {}{}", config.socket, config.waitAtStart ? ", waiting at frame 0" : "");
#else
        std::clog << "Lens: this build has no inspection server (it was built without LENS_INSPECT): the socket " << config.socket << " is not opened\n";
#endif
    }

    EngineImpl::EngineImpl(Subsystems&& parts) :
        backend_(parts.backend),
        gpuName_(parts.device->name()),
        settingsFile_(std::move(parts.settingsFile)),
        telemetry_(std::move(parts.telemetry)),
        thumbnails_(std::move(parts.thumbnails)),
        profiler_(std::move(parts.profiler)),
        meter_(std::make_unique<TelemetryMeter>(*telemetry_)),
        input_(std::move(parts.input)),
        actions_(std::move(parts.actions)),
        window_(std::move(parts.window)),
        device_(std::move(parts.device)),
        target_(std::move(parts.target)),
        settings_(std::move(parts.settings)),
        assets_(std::move(parts.assets)),
        canvas_(std::move(parts.canvas)),
        entityTypes_(std::move(parts.entityTypes)),
        scene_(std::move(parts.scene)),
        bodies_(std::move(parts.bodies)),
        particles_(std::make_unique<ParticleSystem>(*scene_)),
        lightProbes_(std::make_unique<LightProbes>(*device_)),
        physics_(std::move(parts.physics)),
        audio_(std::move(parts.audio)),
        renderer_(std::move(parts.renderer)),
        stats_(std::move(parts.stats)),
        tools_(std::move(parts.tools)),
        frame_(std::move(parts.frame))
    {
        updateCanvasScreen();
        if (renderer_) renderer_->setLightProbes(lightProbes_.get());
        profiler_->setInfoProvider([this] {
            return ProfileRunInfo{version(), backend_ == Backend::Vulkan ? "vulkan" : "null", gpuName_, settings_->current()};
        });
        LENS_LOG(info, "Engine {} created: {} backend, GPU \"{}\"{}", version(), backend_ == Backend::Vulkan ? "Vulkan" : "null", gpuName_,
                 window_ ? ", with a window" : ", headless");
    }

    void EngineImpl::updateCanvasScreen()
    {
        if (window_) {
            const SizeI size = window_->size();
            canvas_->setScreen({static_cast<float>(size.width), static_cast<float>(size.height)}, window_->contentScale());
        } else {
            const SizeI size = settings_->current().graphics.windowSize; // nothing to look at: the size a window would have, a unit is a pixel
            canvas_->setScreen({static_cast<float>(size.width), static_cast<float>(size.height)}, 1.0f);
        }
    }

    EngineImpl::~EngineImpl()
    {
#if LENS_INSPECT && LENS_LOGGING
        Log::setTap({}, Log::Level::off); // the log no longer tells the inspector: it is about to go
#endif
        // The GPU may still be working on the last frames; wait before the renderer's resources are destroyed.
        if (device_) device_->waitIdle();
        LENS_LOG(info, "Engine released after {} frames", frame_->frameCount());
    }

    void EngineImpl::setControlHints(const ControlHint* hints, size_t count)
    {
        thread_.check("Engine::setControlHints");
        tools_->setControlHints(hints, count, settings_->current().developer);
    }

    ApplyResult EngineImpl::applySettings(const EngineSettings& wanted)
    {
        thread_.check("Engine::applySettings");
        ApplyResult result;
        result.applied = guarded(false, [&] {
            result = settings_->apply(wanted);
            tools_->refresh(settings_->current().developer);
            return true;
        });
        return result;
    }

    bool EngineImpl::saveSettings()
    {
        thread_.check("Engine::saveSettings");
        return guarded(false, [&] {
            if (settingsFile_.empty()) throw std::runtime_error("saveSettings: there is no settings file (EngineConfig::settingsFile)");
            saveSettingsFile(settingsFile_, settings_->current(), actions_.get());
            return true;
        });
    }

    ApplyResult EngineImpl::loadSettings()
    {
        thread_.check("Engine::loadSettings");
        ApplyResult result;
        result.applied = guarded(false, [&] {
            if (settingsFile_.empty()) throw std::runtime_error("loadSettings: there is no settings file (EngineConfig::settingsFile)");
            EngineSettings loaded = settings_->current(); // what the file leaves out stays as it is
            loadSettingsFile(settingsFile_, loaded, actions_.get());
            result = settings_->apply(loaded);
            tools_->refresh(settings_->current().developer);
            return true;
        });
        return result;
    }

#if LENS_INSPECT
    // A hitch the profiler found since the last look is an event (the profiler finds them while it is on: developer.profiler).
    void EngineImpl::tellHitches()
    {
        const size_t count = profiler_->hitchCount();
        if (count == 0) return;
        const HitchCapture& latest = profiler_->hitchAt(count - 1);
        if (hitchTold_ && latest.frame == lastHitchFrame_) return;
        hitchTold_ = true;
        lastHitchFrame_ = latest.frame;
        inspector_->emit("hitch", {{"frame", Zoom::uint64Text(latest.frame)}, {"frameMs", latest.frameMs}, {"thresholdMs", latest.thresholdMs}});
    }
#endif

    bool EngineImpl::beginFrame()
    {
        thread_.check("Engine::beginFrame");
#if LENS_INSPECT
        if (inspector_) {
            tellHitches();
            inspector_->atFrameStart(); // the inspection point: requests run here, between two frames, and the engine may be held here
        }
#endif
        profiler_->configure(static_cast<size_t>(settings_->current().developer.historyFrames), settings_->current().developer.hitchMs);
        profiler_->startFrame(settings_->current().developer.profiler, frame_->frameCount());
#if LENS_INSPECT
        if (inspector_) { // what the inspection point cost this frame's thread, as scopes of the profile (the hold, waiting for the tool, is not counted)
            const Zoom::Inspector::Work work = inspector_->lastWork();
            profiler_->recordScope("Inspect: pump", 0.0, work.pumpMs);
            profiler_->recordScope("Inspect: trace", 0.0, work.traceMs);
        }
#endif
        allocationsAtStart_ = allocationTotals();
        {
            LENS_PROFILE(*profiler_, "Canvas screen");
            updateCanvasScreen(); // the window may have been resized or moved to another screen since the last frame
        }
        const bool collect = settings_->current().developer.collectStats;
        auto stageStart = std::chrono::steady_clock::now();

        {
            LENS_PROFILE(*profiler_, "Events");
            if (window_) {
                window_->pollEvents();
                if (window_->closeRequested()) frame_->requestQuit();
                // The player can change the mode without us (the green button on macOS, the system's own shortcuts): the setting follows the window.
                if (window_->mode() != settings_->current().graphics.windowMode) settings_->adoptWindowMode(window_->mode());
            }
            if (frame_->quitRequested()) { return false; }

            // The overlay key: the one key the engine reads for itself, and only while the developer tools are enabled.
            if (tools_->overlayKeyPressed(settings_->current().developer, *input_)) settings_->toggleOverlay();
            if (tools_->overlayPageKeyPressed(settings_->current().developer, *input_)) tools_->showNextOverlayPage();
        }
        if (collect) stats_->setEventsTime(millisecondsSince(stageStart));

        {
            // What the actions say this frame, from the input that has come in; the list of controls follows when actions or bindings changed.
            LENS_PROFILE(*profiler_, "Actions");
            actions_->update();
            if (actions_->revision() != actionsRevision_) {
                actionsRevision_ = actions_->revision();
                tools_->setActionHints(actions_->controlHints(), settings_->current().developer);
            }
        }

        {
            LENS_PROFILE(*profiler_, "Clock");
            const PhysicsSettings& physicsSettings = settings_->current().physics;
            frame_->setFixedStep(1.0 / physicsSettings.stepsPerSecond, physicsSettings.timeScale);
            scene_->setPhysics(physics_.get(), frame_->fixedStep());
            frame_->advance();
            if (collect && frame_->frameCount() > 0) {
                stats_->addFrameTime(frame_->deltaTime() * 1000.0); // the first frame has no predecessor
            }
            tools_->frameStarted(frame_->deltaTime(), settings_->current().developer);

            // What was drawn on the canvas in the last frame was shown by it, and stays until a frame begins (so a picture made after the last frame has
            // it, and a frame that does not happen, because the engine is quitting, does not take it away).
            canvas_->clear();
        }

        stageStart = std::chrono::steady_clock::now();
        PhysicsStats physics;
        // The fixed steps first (as many as the time that passed asks for), then the entities' frame, then the things that touched are told.
        guardedVoid([&] {
            scene_->setFrame(*input_, frame_->deltaTime(), frame_->time());
            // Every fixed step: the entities' own fixed updates, then the simulation moves the bodies. Then the frame draws the bodies between the last two steps.
            bodies_->setThreads(resolveThreads(settings_->current().performance.threads)); // changes only when the setting did
            bodies_->setMaxBodies(settings_->current().physics.maxBodies);                  // the same
            assets_->setLoadWorkers(resolveThreads(settings_->current().performance.threads) - 1); // the loads that run in the background; none with one thread
            {
                // What the workers have read of the files that load in the background is made now, a few milliseconds a frame at most, before the entities look at it.
                LENS_PROFILE(*profiler_, "Asset loads");
                assets_->updateLoads(loadBudgetMilliseconds);
            }
            const int steps = frame_->takeFixedSteps();
            for (int step = 0; step < steps; ++step) {
                {
                    LENS_PROFILE(*profiler_, "Fixed update");
                    runFixedUpdates(*scene_, 1);
                }
                LENS_PROFILE(*profiler_, "Physics step");
                const auto stepStart = std::chrono::steady_clock::now();
                bodies_->step(frame_->fixedStep());
                physics.stepMs += millisecondsSince(stepStart);
                ++physics.steps;
            }
            {
                LENS_PROFILE(*profiler_, "Physics interpolate");
                bodies_->interpolate(frame_->fixedAlpha());
            }
            {
                LENS_PROFILE(*profiler_, "Update");
                updateEntities(*scene_, *assets_, *input_, frame_->deltaTime(), frame_->time());
            }
            {
                LENS_PROFILE(*profiler_, "Particles");
                particles_->update(frame_->deltaTime() * settings_->current().physics.timeScale);
            }
            {
                LENS_PROFILE(*profiler_, "Physics events");
                physics_->updateEvents();
            }
            LENS_PROFILE(*profiler_, "Audio");
            audio_->update(frame_->deltaTime(), settings_->current().audio);
        });
        if (collect) {
            stats_->setEntitiesTime(millisecondsSince(stageStart));
            physics.bodies = static_cast<uint32_t>(bodies_->bodyCount());
            physics.awakeBodies = static_cast<uint32_t>(bodies_->awakeBodyCount());
            physics.threads = static_cast<uint32_t>(bodies_->threads());
            stats_->setPhysics(physics);
        }
        return true;
    }

    void EngineImpl::endFrame()
    {
        thread_.check("Engine::endFrame");
        const DeveloperSettings& developer = settings_->current().developer;
        DebugDrawImpl& debugShapes = tools_->debug();
        FrameFigures figures;
        guardedVoid([&] {
            if (debugShapes.enabled()) {
                LENS_PROFILE(*profiler_, "Debug shapes");
                drawColliders(*scene_, debugShapes);
            }
            LENS_PROFILE(*profiler_, "Render");
            const CanvasFrame canvasFrame{canvas_.get(), canvas_->pixelsPerUnit()};
            if (renderer_) figures.drawn = renderer_->drawFrame(*scene_, tools_->overlayFrame(developer), debugShapes.enabled() ? &debugShapes.vertices() : nullptr, &canvasFrame, particles_.get());
        });
        {
            LENS_PROFILE(*profiler_, "Frame end");
            input_->newFrame();
            tools_->frameFinished();
            frame_->finishFrame();
            assets_->frameFinished(frame_->frameCount(), target_ ? target_->framesInFlight() : 1);
        }

        if (developer.collectStats) {
            figures.target = target_.get();
            figures.entities = static_cast<uint32_t>(scene_->entityCount());
            figures.meshes = static_cast<uint32_t>(assets_->meshCount());
            figures.materials = static_cast<uint32_t>(assets_->materialCount());
            figures.meshBytes = assets_->meshBytes();
            figures.textureBytes = assets_->textureBytes();
        }
        {
            LENS_PROFILE(*profiler_, "Statistics");
            const AllocationTotals allocationsNow = allocationTotals();
            stats_->setAllocations({allocationsAreCounted(), allocationsNow.allocations - allocationsAtStart_.allocations, allocationsNow.bytes - allocationsAtStart_.bytes});
            stats_->frameFinished(developer.collectStats, figures);
        }
        meter_->emit();
        profiler_->finishFrame(stats_->stats());
    }

    bool EngineImpl::registerEntity(const char* name, EntityFactory factory, void* userData)
    {
        thread_.check("Engine::registerEntity");
        return guarded(false, [&] {
            if (name == nullptr || *name == '\0' || factory == nullptr) throw std::invalid_argument("registerEntity needs a name and a factory");
            entityTypes_->add(name, factory, userData);
            return true;
        });
    }

    bool EngineImpl::renderToImage(SizeI size, uint8_t* rgba, size_t capacity)
    {
        thread_.check("Engine::renderToImage");
        return guarded(false, [&] {
            if (size.width <= 0 || size.height <= 0) throw std::invalid_argument("renderToImage needs a size");
            const size_t bytes = rgbaByteCount(static_cast<size_t>(size.width), static_cast<size_t>(size.height));
            if (rgba == nullptr || capacity < bytes) throw std::invalid_argument("renderToImage: the buffer is too small");

            // Pictures made without a window use the anti-aliasing setting too, so a screenshot looks like the window.
            auto target = device_->createOffscreenTarget({static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)});
            ImageData image;
            {
                Renderer renderer(*device_, *target, *assets_, renderSettingsFrom(settings_->current().graphics)); // a picture looks like the window
                renderer.setLightProbes(lightProbes_.get());
                renderer.setSessionCamera(&sessionCamera_); // a picture is drawn from the camera a tool chose too
                // The canvas is shown at the size that fits it in the picture (the same as the window's when the picture has the window's size).
                const Size screen = canvas_->size();
                const float fit = screen.width > 0.0f && screen.height > 0.0f
                                          ? std::min(static_cast<float>(size.width) / screen.width, static_cast<float>(size.height) / screen.height)
                                          : 1.0f;
                const CanvasFrame canvasFrame{canvas_.get(), fit};
                // Temporal anti-aliasing and the global illumination blend frames (and the second needs the picture of the one before), and a picture made by itself has only the one: a whole sequence is drawn, so the picture is the one that the window settles on.
                const uint32_t frames = settings_->current().graphics.taa || settings_->current().graphics.ssgi ? taaSequenceLength : 1;
                for (uint32_t i = 0; i < frames; ++i) {
                    renderer.drawFrame(*scene_, tools_->overlayFrame(settings_->current().developer), tools_->debug().enabled() ? &tools_->debug().vertices() : nullptr,
                                       &canvasFrame, particles_.get());
                }
                // readback() waits for the GPU, so the renderer's resources are not destroyed while still in use.
                image = target->readback();
            }
            std::copy(image.pixels.begin(), image.pixels.end(), rgba);
            return true;
        });
    }

    size_t EngineImpl::bakeLightProbes(int bounces)
    {
        thread_.check("Engine::bakeLightProbes");
        return guarded(size_t{0}, [&] {
            struct Job {
                EntityId entity;
                LightProbeVolume volume;
                Vec3 center;
            };
            std::vector<Job> jobs;
            for (const auto [handle, volume] : scene_->registry().view<const LightProbeVolume>().each()) {
                const EntityId entity{static_cast<uint32_t>(entt::to_integral(handle))};
                if (!isValidVolume(volume)) {
                    throw std::invalid_argument("the light probe volume of '" + std::string(scene_->name(entity)) + "' cannot be baked: it needs a size, at least two probes on each axis and at most " + std::to_string(maxLightProbes) + " together");
                }
                jobs.push_back({entity, volume, scene_->worldTransform(entity).position});
            }
            if (jobs.empty()) return size_t{0};
            lightProbes_->clear(); // the first picture is taken without any probes: the light that is there without them
            size_t baked = 0;
            for (int bounce = 0; bounce < std::clamp(bounces, 1, 3); ++bounce) {
                baked = 0;
                for (const Job& job : jobs) {
                    const HdrImage image = bakeProbes(*device_, *assets_, *scene_, job.volume, job.center, bounce == 0 ? nullptr : lightProbes_.get());
                    lightProbes_->set(job.entity, job.volume, job.center, image);
                    baked += static_cast<size_t>(probeCount(job.volume));
                }
            }
            LENS_LOG(info, "Light probes baked: {} in {} volume(s), {} bounce(s)", baked, jobs.size(), std::clamp(bounces, 1, 3));
            return baked;
        });
    }

    void EngineImpl::clearLightProbes()
    {
        thread_.check("Engine::clearLightProbes");
        guardedVoid([&] { lightProbes_->clear(); });
    }

    size_t EngineImpl::lightProbeCount() const
    {
        size_t total = 0;
        for (const auto [handle, volume] : scene_->registry().view<const LightProbeVolume>().each()) {
            const EntityId entity{static_cast<uint32_t>(entt::to_integral(handle))};
            if (lightProbes_->has(entity)) total += static_cast<size_t>(probeCount(volume));
        }
        return total;
    }

    bool EngineImpl::renderToFile(SizeI size, const char* pngPath)
    {
        thread_.check("Engine::renderToFile");
        return guarded(false, [&] {
            if (pngPath == nullptr) throw std::invalid_argument("renderToFile needs a path");
            std::vector<uint8_t> pixels(rgbaByteCount(static_cast<size_t>(std::max(size.width, 0)), static_cast<size_t>(std::max(size.height, 0))));
            if (!renderToImage(size, pixels.data(), pixels.size())) throw std::runtime_error("rendering failed");
            ImageData image{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height), std::move(pixels)};
            saveImage(pngPath, image);
            return true;
        });
    }

} // Lens::Internal
