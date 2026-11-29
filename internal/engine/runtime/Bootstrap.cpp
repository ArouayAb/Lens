#include "engine/runtime/Bootstrap.hpp"
#include "util/diagnostics/Log.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include "backends/BackendSelector.hpp"
#include "engine/runtime/CapabilityProbe.hpp"
#include "engine/settings/SettingsImpl.hpp"

namespace Lens::Internal {

    Subsystems bootstrap(const EngineConfig& config)
    {
        Subsystems parts;
        const std::string title = config.window.title != nullptr ? config.window.title : "Lens";

        // The input comes first: the player's bindings in the settings file go to the actions, which wait for the game to define them.
        parts.telemetry = std::make_unique<Telemetry>();
        parts.thumbnails = std::make_unique<ThumbnailRing>();
        parts.profiler = std::make_unique<ProfilerImpl>(*parts.telemetry);
        parts.input = std::make_unique<InputImpl>();
        parts.actions = std::make_unique<ActionsImpl>(*parts.input);

        // The settings the engine starts with: the game's, with the player's settings file on top of them.
        EngineSettings wanted = config.settings;
        parts.settingsFile = config.settingsFile != nullptr ? config.settingsFile : "";
        if (!parts.settingsFile.empty() && std::filesystem::exists(parts.settingsFile)) {
            try {
                loadSettingsFile(parts.settingsFile, wanted, parts.actions.get());
            } catch (const std::exception& error) {
                std::clog << "Lens: " << error.what() << "; the settings of the game are used\n"; // a damaged file must not stop the game
                LENS_LOG(warn, "{}; the settings of the game are used", error.what());
                wanted = config.settings;
            }
        }

        if (!config.headless) {
            const GraphicsSettings& graphics = wanted.graphics;
            const SizeI size{std::clamp(graphics.windowSize.width, minimumWindowSide, maximumWindowSide),
                             std::clamp(graphics.windowSize.height, minimumWindowSide, maximumWindowSide)};
            parts.window = std::make_unique<GlfwWindow>(WindowSettings{title, size, config.window.resizable}, *parts.input);
        }

        // What the graphics backend needs to know about the window.
        Rhi::NativeWindow native;
        if (parts.window) {
            native.handle = parts.window->handle();
            GlfwWindow* window = parts.window.get();
            native.framebufferSize = [window]() {
                const SizeI size = window->framebufferSize();
                return Rhi::Extent{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
            };
        }
        const Rhi::DeviceDesc deviceDesc{parts.window ? &native : nullptr, config.device.validation};

        Backends::BackendChoice choice = Backends::selectBackend(config.device.backend, deviceDesc);
        parts.device = std::move(choice.device);
        parts.backend = choice.backend;
        if (parts.window) parts.target = parts.device->createWindowTarget(native);

        // What this machine supports, and the settings limited to it. The anisotropy ceiling goes in before any texture exists.
        const Capabilities capabilities = probeCapabilities(*parts.device, parts.target.get(), parts.window != nullptr);
        parts.settings = std::make_unique<SettingsController>(wanted, capabilities, *parts.device, parts.target.get(), parts.window.get());

        parts.assets = std::make_unique<AssetsImpl>(*parts.device);
        parts.canvas = std::make_unique<CanvasImpl>(*parts.assets);
        parts.entityTypes = std::make_unique<EntityTypeRegistry>(&globalEntityTypes());
        registerBuiltinEntities(*parts.entityTypes);
        parts.scene = std::make_unique<SceneImpl>(*parts.assets, *parts.entityTypes);
        parts.scene->setActions(parts.actions.get());
        parts.scene->setProfiler(parts.profiler.get());
        parts.bodies = std::make_unique<RigidBodyWorld>(*parts.scene);
        parts.physics = std::make_unique<PhysicsImpl>(*parts.scene, *parts.canvas, *parts.bodies);
        // The sound: a device, unless the engine is headless (nothing to look at, nothing to hear) or the game asked for none.
        const bool wantDevice = config.audio.output == AudioOutput::Device || (config.audio.output == AudioOutput::Auto && !config.headless);
        parts.audio = std::make_unique<AudioImpl>(*parts.scene, *parts.assets, wantDevice);
        if (parts.target) {
            parts.renderer = std::make_unique<Renderer>(*parts.device, *parts.target, *parts.assets,
                                                        renderSettingsFrom(parts.settings->current().graphics));
            parts.renderer->setProfiler(parts.profiler.get());
            parts.renderer->setTelemetry(*parts.telemetry, *parts.thumbnails);
            parts.settings->setRenderer(parts.renderer.get());
        }
        parts.settings->setAssets(parts.assets.get());
        parts.settings->setInput(parts.input.get(), parts.actions.get());
        parts.settings->putIntoEffect();

        parts.stats = std::make_unique<StatsRecorder>(*parts.device, *parts.telemetry);
        OverlayInfo info;
        info.version = version();
        info.gpu = parts.device->name();
        info.backend = parts.backend == Backend::Vulkan ? "VULKAN" : "NULL";
        parts.tools = std::make_unique<DeveloperTools>(parts.stats->collector(), parts.window.get(), parts.target.get(), title, std::move(info), parts.profiler.get(), parts.telemetry.get());
        parts.tools->refresh(parts.settings->current().developer);

        const PhysicsSettings& physics = parts.settings->current().physics;
        parts.frame = std::make_unique<FrameLoop>(config.clock.fixed, config.clock.fixedTime, 1.0 / physics.stepsPerSecond, config.clock.maxFixedSteps);
        parts.frame->setFixedStep(1.0 / physics.stepsPerSecond, physics.timeScale);
        parts.scene->setPhysics(parts.physics.get(), parts.frame->fixedStep());
        return parts;
    }

} // Lens::Internal
