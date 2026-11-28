#pragma once

#include <memory>
#include "BenchScene.hpp"

namespace Bench {

    // The physics scene: a yard of stacked crates, tens of thousands of rigid bodies. A second and a half in, heavy blocks are thrown into the stacks and the bottom layer of every other block is
    // taken away, and the cargo spills across the yard. While it does, workers are moved with `Physics::move` and rays and overlap tests are cast every frame, and dust bursts at the foot of the
    // blocks. It scores the time of the physics step (the work of the CPU), on the engine's real-time clock (docs/benchmark.md, finding 1).
    [[nodiscard]] std::unique_ptr<BenchScene> makeAvalancheScene();

    struct DocksLayout;
    struct CargoState;

    // Where the cargo stands: the rectangle on the ground, from x0 to x1 and z0 (near) to z1 (far).
    struct YardRegion {
        float x0{-115.0f};
        float z0{-52.0f};
        float x1{115.0f};
        float z1{-140.0f};
    };

    // The yard of crates and what goes on in it, as a part that other scenes can have too (the finale): the crates, the ground under them, the workers on the road, the dust, and the collapse.
    class CargoYard {
    public:
        // Adds the making of the yard to `plan`; `crates` is how many bodies the stacks are made of (about: whole blocks).
        static std::shared_ptr<CargoYard> plan(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& docks, size_t crates, const YardRegion& region = {});
        // Every frame, with the time into the scene.
        void update(SceneContext& context, double time);
        // How many crates the yard was made of.
        [[nodiscard]] size_t bodies() const;

    private:
        std::shared_ptr<CargoState> state_;
        size_t answers_{0}; // what the questions found, so that the work is not thrown away
        void collapse(SceneContext& context);
    };

} // Bench
