#include "BenchGame.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "Presets.hpp"
#include "Scoring.hpp"

namespace Bench {

    namespace {

        constexpr uint64_t warmupFrames = 60;   // before the numbers count: assets are made, caches fill, the clocks of the machine settle
        constexpr double quickSeconds = 3.0;

    } // namespace

    size_t BenchGame::onOption(const char* const* arguments, size_t count)
    {
        const size_t taken = parseOption(options_, arguments, count, optionError_);
        if (taken == 0 && !optionError_.empty()) {
            std::cerr << "lens_bench: " << optionError_ << "\n";
            std::exit(2);
        }
        return taken;
    }

    void BenchGame::onConfigure(Lens::EngineConfig& config)
    {
        config.settingsFile = ""; // a benchmark is the same on every machine: it never reads the player's own settings
        applyPreset(config.settings, options_);
    }

    void BenchGame::onStart(Lens::Engine& engine, const Lens::GameInfo& info)
    {
        engine_ = &engine;
        assetDirectory_ = options_.assetDirectory.empty() ? (std::filesystem::path(info.projectDirectory) / "assets").string() : options_.assetDirectory;
        options_.assetDirectory = assetDirectory_;
        context_ = std::make_unique<SceneContext>(engine, options_);

        // The scenes that were asked for, in the order they were asked for (all of them in the order of the run when none were).
        std::vector<std::unique_ptr<BenchScene>> all = makeScenes();
        if (options_.scenes.empty()) {
            scenes_ = std::move(all);
        } else {
            for (const std::string& wanted : options_.scenes) {
                auto found = std::find_if(all.begin(), all.end(), [&](const auto& scene) { return wanted == scene->name(); });
                if (found == all.end()) {
                    std::string names;
                    for (const auto& scene : all) names += std::string(names.empty() ? "" : ", ") + scene->name();
                    std::cerr << "lens_bench: there is no scene '" << wanted << "' (the scenes are " << names << ")\n";
                    std::exit(2);
                }
                scenes_.push_back(std::move(*found));
                all.erase(found);
            }
        }

        // The window is made in screen units, which are not pixels on a Retina screen (2 pixels each): ask for the size that gives the pixels that were chosen, as far as the screen is big enough.
        if (engine.window() != nullptr && options_.window == WindowChoice::Windowed) {
            const float scale = std::max(engine.window()->contentScale(), 0.5f);
            engine.window()->resize({static_cast<int>(static_cast<float>(options_.resolution.width) / scale), static_cast<int>(static_cast<float>(options_.resolution.height) / scale)});
        }

        camera_ = engine.scene().create("Camera").setCamera({.fovY = Lens::Angle::degrees(55.0f), .nearPlane = 0.2f, .farPlane = 2000.0f});
        engine.scene().setActiveCamera(camera_);

        const Lens::SizeI pixels = engine.window() != nullptr ? engine.window()->framebufferSize() : Lens::SizeI{options_.resolution.width, options_.resolution.height};
        run_.gpu = engine.gpuName();
        run_.backend = engine.backend() == Lens::Backend::Vulkan ? "Vulkan" : "Null";
        run_.preset = presetName(options_.preset);
        run_.windowMode = windowName(options_.window);
        run_.resolution = options_.resolution.name;
        run_.pixelsWide = pixels.width;
        run_.pixelsHigh = pixels.height;
        run_.threads = static_cast<unsigned>(engine.stats().physics.threads);
        run_.engineVersion = Lens::version();
        run_.quick = options_.quick;
        std::cout << "Lens benchmark: " << run_.gpu << ", " << run_.resolution << " " << run_.windowMode << ", preset " << run_.preset << ", " << scenes_.size() << " scene(s)" << std::endl;
        state_ = State::Between;
    }

    void BenchGame::startScene()
    {
        context_->clear(); // the scene before stays until now: the last picture of a run (--screenshot) is the last scene's
        BenchScene& scene = *scenes_[sceneIndex_];
        std::cout << "  scene " << (sceneIndex_ + 1) << "/" << scenes_.size() << ": " << scene.name() << " ..." << std::endl;
        scene.build(*context_);
        sceneSeconds_ = options_.seconds > 0.0 ? options_.seconds : (options_.quick ? std::min(quickSeconds, scene.seconds()) : scene.seconds());
        sceneFirstFrame_ = engine_->frameCount();
        sceneFrames_ = 0;
        sceneStartTime_ = engine_->time();
        statistics_ = FrameStatistics{};
        engine_->profiler().startRecording(static_cast<uint32_t>(warmupFrames));
        state_ = State::Running;
    }

    void BenchGame::applyCamera(double time)
    {
        const CameraPath* path = context_->cameraPath();
        if (path == nullptr) return;
        const CameraPose pose = path->at(static_cast<float>(time));
        Lens::Scene& scene = engine_->scene();
        scene.transform(camera_).position = pose.position;
        scene.transform(camera_).rotation = Lens::Quat::lookRotation(pose.target - pose.position);
        // The depth of field looks at what the camera looks at.
        const float focus = std::max(length(pose.target - pose.position), 1.0f);
        if (std::abs(focus - focusDistance_) > 0.02f * focus) {
            focusDistance_ = focus;
            Lens::EngineSettings settings = engine_->settings();
            settings.graphics.dofFocusDistance = focus;
            static_cast<void>(engine_->applySettings(settings));
        }
        if (pose.fovDegrees != cameraFov_) {
            cameraFov_ = pose.fovDegrees;
            scene.setCamera(camera_, {.fovY = Lens::Angle::degrees(pose.fovDegrees), .nearPlane = 0.2f, .farPlane = 2000.0f});
        }
    }

    void BenchGame::onUpdate(double)
    {
        if (engine_ == nullptr || state_ == State::Done) return;
        if (state_ == State::Between) {
            if (sceneIndex_ >= scenes_.size()) {
                finishRun();
                return;
            }
            startScene();
        }
        BenchScene& scene = *scenes_[sceneIndex_];
        const bool frameClock = scene.timeBase() == TimeBase::Frames;
        const double time = frameClock ? static_cast<double>(sceneFrames_) * frameSeconds : engine_->time() - sceneStartTime_;
        applyCamera(time);
        scene.update(*context_, time);

        // What the last finished frame cost (the frame before this one: this one is not drawn yet). The first frames of the scene are warm-up.
        if (sceneFrames_ >= warmupFrames) {
            const Lens::EngineStats& stats = engine_->stats();
            FrameStatistics::Frame frame;
            frame.frameMs = stats.frameTime.latest;
            frame.gpuMs = stats.gpuPassCount > 0 ? stats.gpuPasses[0].milliseconds : 0.0;
            frame.physicsStepMs = stats.physics.stepMs;
            frame.physicsSteps = stats.physics.steps;
            frame.bodies = stats.physics.bodies;
            frame.drawCalls = stats.drawCalls;
            frame.triangles = stats.triangles;
            frame.memoryBytes = stats.memory.process;
            statistics_.add(frame);
        }
        ++sceneFrames_;
        if (time >= sceneSeconds_ && sceneFrames_ > warmupFrames) finishScene();
    }

    void BenchGame::finishScene()
    {
        BenchScene& scene = *scenes_[sceneIndex_];
        engine_->profiler().stopRecording();
        if (!options_.profileDirectory.empty()) {
            const std::string directory = (std::filesystem::path(options_.profileDirectory) / scene.name()).string();
            if (!engine_->profiler().save(directory.c_str())) std::cerr << "lens_bench: the profile of " << scene.name() << " was not saved: " << Lens::lastError() << "\n";
        }
        SceneResult result;
        result.name = scene.name();
        result.metric = scene.metric();
        result.weight = scene.weight();
        result.frames = statistics_.frames();
        result.seconds = statistics_.totalMs() / 1000.0;
        result.averageFrameMs = statistics_.averageFrameMs();
        result.onePercentLowFps = statistics_.onePercentLowFps();
        result.averageGpuMs = statistics_.averageGpuMs();
        result.averagePhysicsStepMs = statistics_.averagePhysicsStepMs();
        result.peakBodies = statistics_.peakBodies();
        result.drawCalls = statistics_.averageDrawCalls();
        result.triangles = statistics_.averageTriangles();
        result.peakMemoryBytes = statistics_.peakMemoryBytes();
        result.measured = scene.measure(result.averageFrameMs, result.averagePhysicsStepMs);
        result.reference = 0.0; // calibrated in step 20.6
        result.score = sceneScore(result.measured, result.reference);
        results_.push_back(result);
        ++sceneIndex_;
        state_ = State::Between;
    }

    void BenchGame::finishRun()
    {
        std::vector<WeightedScore> scores;
        for (const SceneResult& r : results_) {
            if (r.reference > 0.0) scores.push_back({r.score, r.weight});
        }
        run_.overall = weightedGeometricMean(scores);
        // What the run really was, known now: the threads the physics used, and the pixels of the picture.
        run_.threads = static_cast<unsigned>(engine_->stats().physics.threads);
        if (engine_->window() != nullptr) {
            const Lens::SizeI pixels = engine_->window()->framebufferSize();
            run_.pixelsWide = pixels.width;
            run_.pixelsHigh = pixels.height;
        }
        if (run_.pixelsWide != options_.resolution.width || run_.pixelsHigh != options_.resolution.height) {
            std::cout << "\nNote: the picture was " << run_.pixelsWide << "x" << run_.pixelsHigh << " pixels, not " << options_.resolution.width << "x" << options_.resolution.height
                      << ": this screen, or the window mode, does not give that size (borderless or fullscreen use the whole display). Scores are only comparable between runs of the same size.\n";
        }
        std::cout << "\n" << toTable(run_, results_) << std::flush;
        if (!options_.resultsFile.empty()) {
            std::ofstream file(options_.resultsFile);
            file << toJson(run_, results_);
            if (!file) std::cerr << "lens_bench: the results were not written to " << options_.resultsFile << "\n";
            else std::cout << "Results written to " << options_.resultsFile << "\n";
        }
        state_ = State::Done;
        engine_->requestQuit();
    }

    void BenchGame::onShutdown()
    {
        // Nothing to clean: the engine still has the last scene, so that the last picture of a run (--screenshot) shows it, and it goes with the engine.
    }

} // Bench
