#pragma once

#include <string>
#include "BenchScene.hpp"
#include "ModelBounds.hpp"

namespace Bench {

    // The way to the downloaded assets and the ways to put them in the world. A file that is not there is reported once on stderr and the world is built without it (a benchmark run on a machine
    // that has not fetched the assets still runs: it says what is missing).

    [[nodiscard]] std::string modelPath(const Options& options, const std::string& name);
    [[nodiscard]] std::string skyPath(const Options& options, const std::string& name);
    [[nodiscard]] std::string texturePath(const Options& options, const std::string& material, const char* kind);

    struct Placement {
        Lens::Vec3 position{};
        float scale{1.0f};
        float yawDegrees{0.0f};
        float pitchDegrees{0.0f};
        float rollDegrees{0.0f};
    };

    // Puts a model in the world, remembers its entities, and returns its root (an invalid id if the model did not load).
    Lens::EntityId place(SceneContext& context, const std::string& model, const Placement& placement);

    // How a model is made to fit the world: its size is changed to `size` along the side that `by` says, it is put so that its middle (on the ground) is at the position, and its lowest point is at the
    // position's height (unless `onGround` is off). Models come in all units, so most are placed this way.
    enum class FitBy { LongestSide, Height, Width, Depth };
    struct Fit {
        Lens::Vec3 position{};
        float size{1.0f};              // metres
        FitBy by{FitBy::LongestSide};
        float yawDegrees{0.0f};
        float tiltDegrees{0.0f};       // leaning over, about the model's own x (a wreck)
        float rollDegrees{0.0f};       // and about its z
        float sink{0.0f};              // metres below the ground it sits, after tilting (a wreck in the water)
        bool onGround{true};
    };

    // A Fit with the usual four things (the rest left at their defaults).
    [[nodiscard]] Fit fitAt(const Lens::Vec3& position, float size, FitBy by = FitBy::LongestSide, float yawDegrees = 0.0f);

    // A mesh with a material on its own entity at a place, turned about the vertical, and kept by the context (the ground, a wall, a marking).
    Lens::EntityId placeMesh(SceneContext& context, const char* name, Lens::MeshHandle mesh, Lens::MaterialHandle material, const Lens::Vec3& position, float yawDegrees = 0.0f);

    // The scale that makes a model of this box `size` metres by that side (1 for a model that was not measured, or a side with no length).
    [[nodiscard]] float fitScale(const ModelBox& box, FitBy by, float size);

    // The transform that does it for the box: scale, the way it turns, and where its root goes so that the middle of its base is at the position.
    [[nodiscard]] Lens::Transform fitTransform(const ModelBox& box, const Fit& fit);

    // Puts a model in the world so that it fits (see Fit), and returns its root (an invalid id if the model is not there).
    Lens::EntityId placeFitted(SceneContext& context, const std::string& model, const Fit& fit);

    // Puts one part of a pack in the world, by itself, fitted like placeFitted (an invalid id if the pack or the part is not there). The pack's file is loaded once, whatever the number of parts taken.
    Lens::EntityId placePart(SceneContext& context, const std::string& pack, const std::string& part, const Fit& fit);

    // A material made from the three pictures of a Poly Haven material (colour, normal, and the one that holds occlusion, roughness and metal), or a plain stand-in of `fallback` colour when
    // the pictures are not there. `tint` multiplies the colour; `roughness` multiplies the roughness the picture has.
    [[nodiscard]] Lens::MaterialHandle pbrMaterial(SceneContext& context, const std::string& name, const Lens::Color& tint = {1.0f, 1.0f, 1.0f, 1.0f}, float roughness = 1.0f,
                                                   const Lens::Color& fallback = {0.4f, 0.4f, 0.4f, 1.0f});

    // Says that something is not there, once: for the parts of the world that are not models or materials (the sky).
    void noteMissing(const std::string& what);

    // How many files were asked for and not found in this run (for tests and for the run's closing note).
    [[nodiscard]] size_t missingAssetCount();
    void resetMissingAssets();

} // Bench
