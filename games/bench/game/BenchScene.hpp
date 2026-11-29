#pragma once

#include <lens/lens.hpp>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "BuildPlan.hpp"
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
        // A model that was placed on the ground: its entities and the height of the ground, for --check-world.
        struct PropRecord {
            std::string model;
            std::vector<Lens::EntityId> entities;
            float groundY{0.0f};
        };
        void noteProp(const std::string& model, const std::vector<Lens::EntityId>& entities, float groundY) { props_.push_back({model, entities, groundY}); }
        [[nodiscard]] const std::vector<PropRecord>& props() const { return props_; }
        // The assets a scene makes belong to the scene: they are made without names (names are one to an asset in the engine, and a second scene would find them taken) and given back by clear(),
        // after the entities that show them. What is loaded from a file (a model, a texture, a sky) is shared by the engine, so each load is remembered here and given back once.
        Lens::MeshHandle makeMesh(const Lens::MeshData& data)
        {
            const Lens::MeshHandle handle = engine_.assets().createMesh(data);
            if (handle.valid()) meshes_.push_back(handle);
            return handle;
        }
        Lens::MaterialHandle makeMaterial(const Lens::MaterialDesc& description)
        {
            const Lens::MaterialHandle handle = engine_.assets().createMaterial(description);
            if (handle.valid()) materials_.push_back(handle);
            return handle;
        }
        void own(Lens::TextureHandle handle) { if (handle.valid()) textures_.push_back(handle); }
        void own(Lens::ModelHandle handle) { if (handle.valid()) models_.push_back(handle); }
        void own(Lens::EnvironmentHandle handle) { if (handle.valid()) environments_.push_back(handle); }
        // Materials the scene made from a description of its own, found again by a key (a material is made once, not once for each thing that uses it).
        [[nodiscard]] Lens::MaterialHandle cachedMaterial(const std::string& key) const
        {
            const auto found = materialCache_.find(key);
            return found == materialCache_.end() ? Lens::MaterialHandle{} : found->second;
        }
        void cacheMaterial(const std::string& key, Lens::MaterialHandle handle) { materialCache_[key] = handle; }
        // How many assets the scene holds (tests).
        [[nodiscard]] size_t ownedAssets() const { return meshes_.size() + materials_.size() + textures_.size() + models_.size() + environments_.size(); }

        void clear()
        {
            for (const Lens::EntityId entity : spawned_) {
                if (engine_.scene().exists(entity)) engine_.scene().destroy(entity);
            }
            spawned_.clear();
            props_.clear();
            Lens::Assets& assets = engine_.assets();
            for (const Lens::MaterialHandle h : materials_) assets.release(h);
            for (const Lens::TextureHandle h : textures_) assets.release(h);
            for (const Lens::MeshHandle h : meshes_) assets.release(h);
            for (const Lens::ModelHandle h : models_) assets.release(h);
            for (const Lens::EnvironmentHandle h : environments_) assets.release(h);
            materials_.clear();
            textures_.clear();
            meshes_.clear();
            models_.clear();
            environments_.clear();
            materialCache_.clear();
        }

        // Where the camera goes in this scene, by the scene's time.
        void setCameraPath(CameraPath path) { path_ = std::make_unique<CameraPath>(std::move(path)); }
        [[nodiscard]] const CameraPath* cameraPath() const { return path_.get(); }

    private:
        Lens::Engine& engine_;
        const Options& options_;
        std::mt19937 random_;
        std::vector<Lens::EntityId> spawned_;
        std::vector<PropRecord> props_;
        std::vector<Lens::MeshHandle> meshes_;
        std::vector<Lens::MaterialHandle> materials_;
        std::vector<Lens::TextureHandle> textures_;
        std::vector<Lens::ModelHandle> models_;
        std::vector<Lens::EnvironmentHandle> environments_;
        std::map<std::string, Lens::MaterialHandle> materialCache_;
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
        // Whether the scene can be given more or less load (Options::loadScale), so that the stress ramp can run it.
        [[nodiscard]] virtual bool scalable() const { return false; }
        // How long it runs, in seconds of its own clock.
        [[nodiscard]] virtual double seconds() const = 0;

        // Plans the making of the world: adds its steps to `plan` (the runner does them one a frame, with a loading screen), and sets the camera's path. The settings of the preset are in force. What the
        // steps make is remembered by the context; what they need to share goes in members of the scene.
        virtual void build(SceneContext& context, BuildPlan& plan) = 0;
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
