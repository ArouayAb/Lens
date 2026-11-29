#include "BenchGame.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include "CameraCheck.hpp"
#include "FloatingCheck.hpp"
#include "Presets.hpp"
#include "References.hpp"
#include "Scoring.hpp"
#include "StressRamp.hpp"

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

        // The stress ramp runs the scenes that can be given more load, each at a rising scale (see StressRamp.hpp).
        if (options_.stress) {
            scenes_.erase(std::remove_if(scenes_.begin(), scenes_.end(), [](const auto& scene) { return !scene->scalable(); }), scenes_.end());
            options_.loadScale = rampScales().front();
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
        std::cout << "  scene " << (sceneIndex_ + 1) << "/" << scenes_.size() << ": " << scene.name();
        if (options_.loadScale != 1.0f) std::cout << " at " << options_.loadScale << "x the load";
        std::cout << " ..." << std::endl;
        plan_.clear();
        buildStart_ = std::chrono::steady_clock::now();
        scene.build(*context_, plan_);
        sceneSeconds_ = options_.seconds > 0.0 ? options_.seconds : (options_.quick ? std::min(quickSeconds, scene.seconds()) : scene.seconds());
        sceneFrames_ = 0;
        statistics_ = FrameStatistics{};
        state_ = State::Loading;
    }

    void BenchGame::drawLoading(const std::string& label, float fraction)
    {
        LoadingInfo info;
        info.scene = scenes_[sceneIndex_]->name();
        info.label = label;
        info.fraction = fraction;
        info.footer = run_.gpu + "   " + run_.resolution + " " + run_.windowMode + "   preset " + run_.preset;
        drawLoadingScreen(engine_->canvas(), info);
    }

    // One step of the making of the world, and a frame that shows how far it is: the screen is never frozen for longer than the longest step.
    void BenchGame::loadStep()
    {
        drawLoading(plan_.nextLabel(), static_cast<float>(plan_.fraction()));
        plan_.runNext();
        if (plan_.done()) {
            buildSeconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - buildStart_).count();
            std::cout << "    built in " << buildSeconds_ << " s" << std::endl;
            if (options_.checkCamera || options_.checkWorld) {
                checkAfterBuild();
                ++sceneIndex_;
                state_ = State::Between;
                return;
            }
            sceneFirstFrame_ = engine_->frameCount();
            sceneStartTime_ = engine_->time();
            engine_->profiler().startRecording(static_cast<uint32_t>(warmupFrames));
            state_ = State::Running;
        }
    }

    // The checks that run on a scene that was just built (--check-camera, --check-world).
    void BenchGame::checkAfterBuild()
    {
        if (options_.checkCamera) checkSceneCamera();
        if (options_.checkWorld) checkSceneWorld();
    }

    namespace {

        constexpr float farAway = 1e30f; // further than anything in a scene: the start of a search for the lowest or the least

        // The box of an entity's mesh in the world (false for one that has none).
        bool worldBox(Lens::Engine& engine, Lens::EntityId entity, Lens::Vec3& boxMin, Lens::Vec3& boxMax)
        {
            Lens::Scene& world = engine.scene();
            Lens::Vec3 low, high;
            if (!world.hasMesh(entity) || !engine.assets().meshBounds(world.meshRenderer(entity).mesh, &low, &high)) return false;
            const Lens::Mat4 matrix = world.worldMatrix(entity);
            boxMin = {farAway, farAway, farAway};
            boxMax = {-farAway, -farAway, -farAway};
            for (int corner = 0; corner < 8; ++corner) {
                const Lens::Vec3 point = matrix.transformPoint({(corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y, (corner & 4) != 0 ? high.z : low.z});
                boxMin = {std::min(boxMin.x, point.x), std::min(boxMin.y, point.y), std::min(boxMin.z, point.z)};
                boxMax = {std::max(boxMax.x, point.x), std::max(boxMax.y, point.y), std::max(boxMax.z, point.z)};
            }
            return true;
        }

    } // namespace

    // Every model that was placed on the ground rests on it: the lowest point of its meshes in the world is within 5 cm of the ground it was placed on.
    void BenchGame::checkSceneWorld()
    {
        std::vector<PlacedProp> props;
        for (const SceneContext::PropRecord& record : context_->props()) {
            float lowest = farAway;
            for (const Lens::EntityId entity : record.entities) {
                Lens::Vec3 boxMin, boxMax;
                if (worldBox(*engine_, entity, boxMin, boxMax)) lowest = std::min(lowest, boxMin.y);
            }
            if (lowest < farAway) props.push_back({record.model, record.groundY, lowest});
        }
        const std::vector<FloatingProp> floating = findFloating(props);
        worldProblems_ += floating.size();
        if (floating.empty()) {
            std::cout << "    world: " << props.size() << " props, every one rests on the ground" << std::endl;
            return;
        }
        std::cout << "    world: " << floating.size() << " of " << props.size() << " props float more than " << floatingTolerance * 100.0f << " cm above the ground:" << std::endl;
        for (const FloatingProp& prop : floating) std::cout << "      " << prop.name << ": " << prop.height << " m above the ground" << std::endl;
    }

    // The solid things of the world as boxes (what has a mesh, as it is placed), and the camera's path walked through them.
    void BenchGame::checkSceneCamera()
    {
        BenchScene& scene = *scenes_[sceneIndex_];
        const CameraPath* path = context_->cameraPath();
        if (path == nullptr) {
            std::cout << "    no camera path\n";
            return;
        }
        Lens::Scene& world = engine_->scene();
        std::vector<SolidBox> solids;
        world.forEach([&](Lens::EntityId entity) {
            if (!world.hasMesh(entity)) return;
            const std::string name = world.name(entity);
            // What is not in the way of a camera: the sea (it moves, and is flat to look at), and what moves by itself.
            if (name.find("ea") != std::string::npos && (name.find("Sea") != std::string::npos || name.find("sea") != std::string::npos)) return;
            if (name == "Worker" || name == "Guard" || name == "Drone" || name == "Dust" || name == "Rain" || name == "Wrecking block") return;
            Lens::Vec3 boxMin, boxMax;
            if (!worldBox(*engine_, entity, boxMin, boxMax)) return;
            solids.push_back({boxMin, boxMax, name});
        });
        const std::vector<CameraClash> clashes = checkCamera(*path, static_cast<float>(scene.seconds()), solids);
        cameraClashes_ += clashes.size();
        if (clashes.empty()) {
            std::cout << "    camera: clear of " << solids.size() << " solid things" << std::endl;
            return;
        }
        // One line for each stretch of the path that goes wrong, not for every sample.
        std::string lastName;
        float lastTime = -1.0f;
        for (const CameraClash& c : clashes) {
            if (c.name == lastName && c.time - lastTime < 0.35f) {
                lastTime = c.time;
                continue;
            }
            lastName = c.name;
            lastTime = c.time;
            std::cout << "    camera at " << c.time << " s (" << c.position.x << ", " << c.position.y << ", " << c.position.z << ") "
                      << (c.kind == CameraClash::Kind::Inside ? "is inside or touching " : "looks at a surface too close: ") << c.name << " [box " << c.boxMin.x << " " << c.boxMin.y << " " << c.boxMin.z << " to " << c.boxMax.x << " " << c.boxMax.y << " " << c.boxMax.z << "]" << std::endl;
        }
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
        if (state_ == State::Loading) {
            loadStep();
            return;
        }
        BenchScene& scene = *scenes_[sceneIndex_];
        const bool frameClock = scene.timeBase() == TimeBase::Frames;
        const double time = frameClock ? static_cast<double>(sceneFrames_) * frameSeconds : engine_->time() - sceneStartTime_;
        applyCamera(time);
        scene.update(*context_, time);

        // The first frames of the scene are warm-up (the GPU makes what it needs the first time it is asked): the loading screen stays over them, full.
        if (sceneFrames_ < warmupFrames) drawLoading("Getting ready", 1.0f);
        // What the last finished frame cost (the frame before this one: this one is not drawn yet).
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
            frame.gpuBytes = stats.memory.gpuUsed;
            frame.textureBytes = stats.memory.textureBytes;
            frame.meshBytes = stats.memory.meshBytes;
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
        result.peakGpuBytes = statistics_.peakGpuBytes();
        result.peakTextureBytes = statistics_.peakTextureBytes();
        result.peakMeshBytes = statistics_.peakMeshBytes();
        result.buildSeconds = buildSeconds_;
        result.measured = scene.measure(result.averageFrameMs, result.averagePhysicsStepMs);
        result.reference = referenceFor(result.name);
        result.loadScale = options_.loadScale;
        result.score = sceneScore(result.measured, result.reference);
        results_.push_back(result);
        if (options_.stress) {
            // Another turn of the same scene with more load, until it breaks or the scales end.
            const std::optional<size_t> next = nextRampIndex(rampIndex_, result.measured, result.reference);
            RampResult& ramp = ramps_.empty() || ramps_.back().scene != result.name ? ramps_.emplace_back() : ramps_.back();
            ramp.scene = result.name;
            ramp.limit = limitedBy(result.averageFrameMs, result.averageGpuMs);
            const bool broke = result.reference > 0.0 && result.measured > result.reference * breakFactor;
            if (!broke) ramp.lastGoodScale = options_.loadScale;
            ramp.broke = broke;
            if (next) {
                rampIndex_ = *next;
            } else {
                rampIndex_ = 0;
                ++sceneIndex_;
            }
            options_.loadScale = rampScales()[rampIndex_];
        } else {
            ++sceneIndex_;
        }
        state_ = State::Between;
    }

    void BenchGame::finishRun()
    {
        if (options_.checkCamera || options_.checkWorld) {
            if (options_.checkCamera) std::cout << (cameraClashes_ == 0 ? "\nEvery camera path is clear.\n" : "\nSome camera paths go through or too near things.\n");
            if (options_.checkWorld) std::cout << (worldProblems_ == 0 ? "\nEvery prop rests on the ground.\n" : "\nSome props float above the ground.\n");
            std::cout << std::flush;
            std::exit(cameraClashes_ == 0 && worldProblems_ == 0 ? 0 : 1);
        }
        std::vector<WeightedScore> scores;
        for (const SceneResult& r : results_) {
            if (r.reference > 0.0 && r.loadScale == 1.0f) scores.push_back({r.score, r.weight});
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
        std::cout << "\n" << toTable(run_, results_);
        if (!ramps_.empty()) std::cout << "\n" << rampReport(ramps_);
        std::cout << std::flush;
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
