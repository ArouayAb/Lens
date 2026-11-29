#pragma once

#include <lens/lens.hpp>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "BenchScene.hpp"
#include "Options.hpp"
#include "Results.hpp"
#include "LoadingScreen.hpp"
#include "Statistics.hpp"
#include "StressRamp.hpp"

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
        enum class State { Between, Loading, Running, Done };

        void startScene();
        void loadStep();
        void beginMeasuring();
        void drawLoading(const std::string& label, float fraction);
        void finishScene();
        void finishRun();
        void applyCamera(double time);
        void checkSceneCamera();
        void checkSceneWorld();
        void checkAfterBuild();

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
        double buildSeconds_{0.0};     // how long building it took
        double sceneSeconds_{0.0};
        BuildPlan plan_;
        std::chrono::steady_clock::time_point buildStart_;
        FrameStatistics statistics_;
        std::vector<SceneResult> results_;
        std::vector<RampResult> ramps_;   // the stress ramp: what each scene found
        size_t rampIndex_{0};
        size_t worldProblems_{0};         // --check-world: how many props float
        size_t cameraClashes_{0};         // --check-camera: how many moments of how many paths went wrong             // the scale of the ramp that runs now
        RunInfo run_;
        std::string assetDirectory_;
    };

} // Bench
