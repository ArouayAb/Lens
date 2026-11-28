#pragma once

#include <lens/lens.hpp>
#include <memory>
#include <string>
#include <vector>
#include "BenchScene.hpp"
#include "Options.hpp"
#include "Results.hpp"
#include "Statistics.hpp"

namespace Bench {

    // The benchmark: runs its scenes one after the other, each for a fixed time of its own, measures every frame, and prints and writes what it found. The choices (resolution, window mode,
    // preset, scenes) are the command line's.
    class BenchGame final : public Lens::Game {
    public:
        size_t onOption(const char* const* arguments, size_t count) override;
        [[nodiscard]] const char* usage() const override { return usageText(); }
        void onConfigure(Lens::EngineConfig& config) override;
        void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override;
        void onUpdate(double deltaTime) override;
        void onShutdown() override;

    private:
        enum class State { Between, Running, Done };

        void startScene();
        void finishScene();
        void finishRun();
        void applyCamera(double time);

        Options options_;
        std::string optionError_;
        Lens::Engine* engine_{nullptr};
        std::unique_ptr<SceneContext> context_;
        std::vector<std::unique_ptr<BenchScene>> scenes_; // the ones that will run
        size_t sceneIndex_{0};
        State state_{State::Between};
        Lens::EntityId camera_;
        float cameraFov_{0.0f};
        float focusDistance_{0.0f};

        uint64_t sceneFirstFrame_{0};  // the frame the scene was built in
        uint64_t sceneFrames_{0};      // frames of the scene so far
        double sceneStartTime_{0.0};   // engine time when it was built
        double sceneSeconds_{0.0};
        FrameStatistics statistics_;
        std::vector<SceneResult> results_;
        RunInfo run_;
        std::string assetDirectory_;
    };

} // Bench
