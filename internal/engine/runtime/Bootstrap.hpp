#pragma once

#include <lens/app/Engine.hpp>
#include <memory>
#include <string>
#include "engine/input/ActionsImpl.hpp"
#include "engine/assets/AssetsImpl.hpp"
#include "engine/audio/AudioImpl.hpp"
#include "engine/canvas/CanvasImpl.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "engine/tools/DeveloperTools.hpp"
#include "engine/common/FrameLoop.hpp"
#include "engine/profiling/ProfilerImpl.hpp"
#include "engine/physics/PhysicsImpl.hpp"
#include "engine/physics/RigidBodyWorld.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/settings/SettingsController.hpp"
#include "engine/tools/StatsRecorder.hpp"
#include "platform/window/GlfwWindow.hpp"
#include "platform/input/InputImpl.hpp"
#include "rhi/Device.hpp"
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    // Every part of a running engine. The members are in the order they are created, so they are destroyed in the opposite order
    // (also when creating one of them fails halfway): a part never outlives what it needs.
    struct Subsystems {
        std::unique_ptr<Telemetry> telemetry;   // first: the profiler and what is inspected hold a reference to it
        std::unique_ptr<ThumbnailRing> thumbnails; // the renderer keeps the frame thumbnails here, and the inspection server reads them
        std::unique_ptr<ProfilerImpl> profiler; // second: the parts that time themselves hold a pointer to it
        std::unique_ptr<InputImpl> input;
        std::unique_ptr<ActionsImpl> actions;
        std::unique_ptr<GlfwWindow> window; // null in a headless engine
        std::unique_ptr<Rhi::Device> device;
        Backend backend{Backend::Null};
        std::unique_ptr<Rhi::RenderTarget> target; // the window's; null in a headless engine
        std::unique_ptr<SettingsController> settings;
        std::unique_ptr<AssetsImpl> assets;
        std::unique_ptr<CanvasImpl> canvas;
        std::unique_ptr<EntityTypeRegistry> entityTypes;
        std::unique_ptr<SceneImpl> scene;
        std::unique_ptr<RigidBodyWorld> bodies;
        std::unique_ptr<PhysicsImpl> physics;
        std::unique_ptr<AudioImpl> audio;
        std::unique_ptr<Renderer> renderer; // only with a window
        std::unique_ptr<StatsRecorder> stats;
        std::unique_ptr<DeveloperTools> tools;
        std::unique_ptr<FrameLoop> frame;
        std::string settingsFile; // "" for none
    };

    // Makes every part, in the order they need each other, and connects them. This is the one place that knows that order; it does not
    // run anything, and the parts do not know about it. Throws if a part cannot be made (no GPU, no window).
    [[nodiscard]] Subsystems bootstrap(const EngineConfig& config);

} // Lens::Internal
