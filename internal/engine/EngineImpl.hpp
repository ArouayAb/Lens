#pragma once

#include <chrono>
#include "util/Log.hpp"
#include <lens/Engine.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include "engine/AssetsImpl.hpp"
#include "engine/ControlHints.hpp"
#include "engine/DebugDrawImpl.hpp"
#include "engine/OverlayContent.hpp"
#include "engine/Renderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/ScriptSystem.hpp"
#include "engine/StatsCollector.hpp"
#include "platform/Clock.hpp"
#include "platform/GlfwWindow.hpp"
#include "platform/InputImpl.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The object behind the Engine interface: owns the window, the graphics device, the assets, the scene and the
    // renderer, and runs the frame loop. Members are declared in dependency order: they are created top to bottom
    // and destroyed bottom to top.
    class EngineImpl final : public Engine, Immovable {
    public:
        explicit EngineImpl(const EngineConfig& config); // throws; createEngine() catches
        ~EngineImpl();

        void release() override { delete this; }

        Scene& scene() override { return *scene_; }
        Assets& assets() override { return *assets_; }
        Input& input() override { return input_; }
        InputSink& inputSink() override { return input_; }
        Window* window() override { return window_.get(); }

        bool beginFrame() override;
        void endFrame() override;
        void requestQuit() override { quit_ = true; }
        double time() const override { return time_; }
        double deltaTime() const override { return deltaTime_; }
        uint64_t frameCount() const override { return frameCount_; }

        bool registerScript(const char* name, ScriptFactory factory, void* userData) override;

        const EngineSettings& settings() const override { return settings_; }
        const Capabilities& capabilities() const override { return capabilities_; }
        ApplyResult applySettings(const EngineSettings& wanted) override;
        const EngineStats& stats() const override { return stats_.stats(); }

        void setControlHints(const ControlHint* hints, size_t count) override;
        DebugDraw& debug() override { return debug_; }

        Backend backend() const override { return backend_; }
        const char* gpuName() const override { return gpuName_.c_str(); }

        bool renderToImage(SizeI size, uint8_t* rgba, size_t capacity) override;
        bool renderToFile(SizeI size, const char* pngPath) override;

    private:
        // Puts settings (already limited to the capabilities) into effect.
        void putIntoEffect(const EngineSettings& settings);
        // The title suffix and the overlay's controls lines follow the developer switch and the list of controls.
        void refreshControlTexts();

        // What the overlay shows besides the numbers, brought up to date; nullptr when the overlay is off.
        [[nodiscard]] const OverlayFrame* overlayFrame();

        // Process memory, GPU memory and CPU load are asked from the operating system and the driver about once a second.
        void sampleSlowStats();

        std::string title_;
        bool showFrameRate_;
        bool useFixedTime_;
        double fixedTime_;
        Backend backend_{Backend::Null};
        std::string gpuName_;
        EngineSettings settings_;
        Capabilities capabilities_;

        Clock clock_;
        InputImpl input_;
        std::unique_ptr<GlfwWindow> window_; // before the device: the device's surface needs the window to exist
        std::unique_ptr<Rhi::Device> device_;
        std::unique_ptr<AssetsImpl> assets_;
        ScriptRegistryImpl scripts_;
        std::unique_ptr<SceneImpl> scene_;
        std::unique_ptr<Rhi::RenderTarget> target_; // only with a window
        std::unique_ptr<Renderer> renderer_;

        std::vector<ControlHintEntry> controlHints_; // the game's; the engine's own (the overlay key) is added when shown
        DebugDrawImpl debug_;
        StatsCollector stats_;
        OverlayInfo overlayInfo_;
        OverlayFrame overlayFrame_;
        StageTimes stages_;
        MemoryStats memory_; // the slow part (operating system, driver) is refreshed about once a second
        std::chrono::steady_clock::time_point lastSlowSample_{};
        double lastCpuSeconds_{0.0};

        bool quit_{false};
        double time_{0.0};
        double deltaTime_{0.0};
        uint64_t frameCount_{0};
        uint64_t framesThisSecond_{0};
        double secondTimer_{0.0};
    };

} // Lens::Internal
