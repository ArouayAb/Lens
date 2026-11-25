#pragma once

#include <lens/Engine.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <string>
#include "engine/AssetsImpl.hpp"
#include "engine/Renderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/ScriptSystem.hpp"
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

        Backend backend() const override { return backend_; }
        const char* gpuName() const override { return gpuName_.c_str(); }

        bool renderToImage(SizeI size, uint8_t* rgba, size_t capacity) override;
        bool renderToFile(SizeI size, const char* pngPath) override;

    private:
        std::string title_;
        bool showFrameRate_;
        bool useFixedTime_;
        double fixedTime_;
        Backend backend_{Backend::Null};
        std::string gpuName_;

        Clock clock_;
        InputImpl input_;
        std::unique_ptr<GlfwWindow> window_; // before the device: the device's surface needs the window to exist
        std::unique_ptr<Rhi::Device> device_;
        std::unique_ptr<AssetsImpl> assets_;
        ScriptRegistryImpl scripts_;
        std::unique_ptr<SceneImpl> scene_;
        std::unique_ptr<Rhi::RenderTarget> target_; // only with a window
        std::unique_ptr<Renderer> renderer_;

        bool quit_{false};
        double time_{0.0};
        double deltaTime_{0.0};
        uint64_t frameCount_{0};
        uint64_t framesThisSecond_{0};
        double secondTimer_{0.0};
    };

} // Lens::Internal
