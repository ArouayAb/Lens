#pragma once

#include <chrono>
#include <lens/app/Engine.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include "engine/runtime/Bootstrap.hpp"
#include "engine/lighting/LightProbes.hpp"
#include "engine/scene/ParticleSystem.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "engine/telemetry/TelemetryMeter.hpp"
#include "util/diagnostics/AllocationCounter.hpp"
#include "util/threading/ThreadGuard.hpp"

#if LENS_INSPECT
#include "engine/zoom/ZoomFrameAdapter.hpp"
#include "engine/zoom/ZoomSessionAdapter.hpp"
#include "engine/zoom/ZoomThumbnailAdapter.hpp"
#include "engine/zoom/ZoomWorldAdapter.hpp"
#include "engine/zoom/ZoomTraceAdapter.hpp"
#include "zoom/server/Inspector.hpp"
#endif

namespace Lens::Internal {

    // The object behind the Engine interface: the public face of a running engine. It owns the parts (made by bootstrap), forwards each
    // public call to the part that is responsible, and runs the frame in order: events, time, scripts, drawing, statistics. The decisions
    // belong to the parts (SettingsController, DeveloperTools, StatsRecorder, FrameLoop); this class only calls them. Members are
    // declared in dependency order: destroyed bottom to top.
    class EngineImpl final : public Engine, Immovable {
    public:
        explicit EngineImpl(const EngineConfig& config); // throws; createEngine() catches
        ~EngineImpl();

        void release() override { delete this; }

        Scene& scene() override { return *scene_; }
        Assets& assets() override { return *assets_; }
        Input& input() override { return *input_; }
        InputSink& inputSink() override { return *input_; }
        Actions& actions() override { return *actions_; }
        Physics& physics() override { return *physics_; }
        Audio& audio() override { return *audio_; }
        Window* window() override { return window_.get(); }

        bool beginFrame() override;
        void endFrame() override;
        void requestQuit() override { frame_->requestQuit(); }
        double time() const override { return frame_->time(); }
        double deltaTime() const override { return frame_->deltaTime(); }
        uint64_t frameCount() const override { return frame_->frameCount(); }

        bool registerEntity(const char* name, EntityFactory factory, void* userData) override;

        const EngineSettings& settings() const override { return settings_->current(); }
        const Capabilities& capabilities() const override { return settings_->capabilities(); }
        ApplyResult applySettings(const EngineSettings& wanted) override;
        const char* settingsFile() const override { return settingsFile_.c_str(); }
        bool saveSettings() override;
        ApplyResult loadSettings() override;
        const EngineStats& stats() const override { return stats_->stats(); }

        void setControlHints(const ControlHint* hints, size_t count) override;
        Profiler& profiler() override { return *profiler_; }
        DebugDraw& debug() override { return tools_->debug(); }
        Canvas& canvas() override { return *canvas_; }

        Backend backend() const override { return backend_; }
        const char* gpuName() const override { return gpuName_.c_str(); }

        bool renderToImage(SizeI size, uint8_t* rgba, size_t capacity) override;
        bool renderToFile(SizeI size, const char* pngPath) override;
        size_t bakeLightProbes(int bounces) override;
        void clearLightProbes() override;
        size_t lightProbeCount() const override;

    private:
        explicit EngineImpl(Subsystems&& parts);

        // Starts the inspection server when the configuration asks for it (and says so when this build has none).
        void startInspection(const InspectConfig& config);

        // The canvas is told how big its screen is: the window, or without one the size the settings ask for.
        void updateCanvasScreen();

        ThreadGuard thread_; // every call comes from the thread that made the engine
        Backend backend_;
        std::string gpuName_;
        std::string settingsFile_;

        std::unique_ptr<Telemetry> telemetry_;   // first: what emits signals points to it
        std::unique_ptr<ThumbnailRing> thumbnails_; // the renderer writes it
        std::unique_ptr<ProfilerImpl> profiler_; // what times itself points to it
        std::unique_ptr<TelemetryMeter> meter_;  // the core measuring itself (after the core)
        std::unique_ptr<InputImpl> input_;
        std::unique_ptr<ActionsImpl> actions_;
        std::unique_ptr<GlfwWindow> window_; // before the device: the device's surface needs the window to exist
        std::unique_ptr<Rhi::Device> device_;
        std::unique_ptr<Rhi::RenderTarget> target_; // only with a window
        std::unique_ptr<SettingsController> settings_;
        std::unique_ptr<AssetsImpl> assets_;
        std::unique_ptr<CanvasImpl> canvas_;
        std::unique_ptr<EntityTypeRegistry> entityTypes_;
        std::unique_ptr<SceneImpl> scene_;
        std::unique_ptr<RigidBodyWorld> bodies_;
        std::unique_ptr<ParticleSystem> particles_; // after the scene it reads
        std::unique_ptr<LightProbes> lightProbes_;  // after the device it makes textures with
        std::unique_ptr<PhysicsImpl> physics_;
        std::unique_ptr<AudioImpl> audio_; // after the scene and the assets it reads; before the renderer is irrelevant
        std::optional<Camera> sessionCamera_;      // the camera a tool chose (camera.set): before the renderer, which reads it every frame
        std::unique_ptr<Renderer> renderer_;
        std::unique_ptr<StatsRecorder> stats_;
        std::unique_ptr<DeveloperTools> tools_;
        std::unique_ptr<FrameLoop> frame_;
        AllocationTotals allocationsAtStart_; // what had been allocated when the frame began
        uint64_t actionsRevision_{0}; // the revision of the actions the list of controls was made from
#if LENS_INSPECT
        // Last: they are destroyed first, so the server's thread is gone before what it reads.
        void tellHitches();
        bool hitchTold_{false};
        uint64_t lastHitchFrame_{0};
        std::unique_ptr<ZoomSessionAdapter> sessionHost_;
        std::unique_ptr<ZoomFrameAdapter> frameHost_;
        std::unique_ptr<ZoomTraceAdapter> traceHost_;
        std::unique_ptr<ZoomThumbnailAdapter> thumbnailHost_;
        std::unique_ptr<ZoomWorldAdapter> worldHost_;
        std::unique_ptr<Zoom::Inspector> inspector_;
#endif
    };

} // Lens::Internal
