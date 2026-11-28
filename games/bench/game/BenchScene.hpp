#pragma once

#include <lens/lens.hpp>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "CameraPath.hpp"
#include "Options.hpp"

namespace Bench {

    // How a scene's own clock goes. Frames: a frame is 1/60 of a second whatever it took, so the camera shows the same pictures in every run and the scene is a fixed number of frames (for
    // the graphics scenes: how long the machine takes for the same pictures is the measure). RealTime: the clock of the engine, which the physics follows (it has no step of its own to the frame
    // yet, see docs/benchmark.md, finding 1).
    enum class TimeBase { Frames, RealTime };

    inline constexpr double frameSeconds = 1.0 / 60.0;

    // What a scene is given to build its world in: the engine, the choices of the run, and the list the runner clears when the scene is over.
    class SceneContext {
    public:
        SceneContext(Lens::Engine& engine, const Options& options) : engine_(engine), options_(options), random_(options.seed) {}

        [[nodiscard]] Lens::Engine& engine() const { return engine_; }
        [[nodiscard]] const Options& options() const { return options_; }
        // The same numbers in every run with the same seed.
        [[nodiscard]] std::mt19937& random() { return random_; }

        // Remembers an entity, so that it goes when the scene ends.
        Lens::EntityId keep(Lens::EntityId entity)
        {
            spawned_.push_back(entity);
            return entity;
        }
        void keep(const std::vector<Lens::EntityId>& entities) { spawned_.insert(spawned_.end(), entities.begin(), entities.end()); }
        [[nodiscard]] const std::vector<Lens::EntityId>& spawned() const { return spawned_; }
        void clear()
        {
            for (const Lens::EntityId entity : spawned_) {
                if (engine_.scene().exists(entity)) engine_.scene().destroy(entity);
            }
            spawned_.clear();
        }

        // Where the camera goes in this scene, by the scene's time.
        void setCameraPath(CameraPath path) { path_ = std::make_unique<CameraPath>(std::move(path)); }
        [[nodiscard]] const CameraPath* cameraPath() const { return path_.get(); }

    private:
        Lens::Engine& engine_;
        const Options& options_;
        std::mt19937 random_;
        std::vector<Lens::EntityId> spawned_;
        std::unique_ptr<CameraPath> path_;
    };

    // One scene of the benchmark: builds a world, moves things in it, and says what its score is made from.
    class BenchScene {
    public:
        virtual ~BenchScene() = default;

        [[nodiscard]] virtual const char* name() const = 0;
        // What the score of the scene is made from, as the column of the results says it.
        [[nodiscard]] virtual const char* metric() const { return "frame ms"; }
        // How much the scene counts in the overall score.
        [[nodiscard]] virtual double weight() const { return 1.0; }
        [[nodiscard]] virtual TimeBase timeBase() const { return TimeBase::Frames; }
        // How long it runs, in seconds of its own clock.
        [[nodiscard]] virtual double seconds() const = 0;

        // Makes the world and sets the camera's path. The settings of the preset are in force.
        virtual void build(SceneContext& context) = 0;
        // Every frame, with the time into the scene.
        virtual void update(SceneContext& context, double time)
        {
            static_cast<void>(context);
            static_cast<void>(time);
        }
        // The number the score is made from, in the units of metric(): the smaller the better.
        [[nodiscard]] virtual double measure(double averageFrameMs, double averagePhysicsStepMs) const
        {
            static_cast<void>(averagePhysicsStepMs);
            return averageFrameMs;
        }
    };

    // Every scene there is, in the order of the run.
    [[nodiscard]] std::vector<std::unique_ptr<BenchScene>> makeScenes();

} // Bench
