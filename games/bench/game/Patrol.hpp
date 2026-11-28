#pragma once

#include <memory>
#include "Avalanche.hpp"
#include "BenchScene.hpp"

namespace Bench {

    // The CPU scene: guards walk routes through the yard and the streets, each moved with `Physics::move` (a sweep that slides along what it meets), looking ahead with a ray and an overlap, with
    // drones that sweep a sphere down to the ground under them, among a few hundred static colliders (stacks of cargo and containers). Hundreds of queries and moves a frame, every frame, and
    // some of the guards carry a spot light. It scores the frame time, on the frame clock, so every run does the same work.
    [[nodiscard]] std::unique_ptr<BenchScene> makePatrolScene();

    struct DocksLayout;
    struct PatrolState;

    // The patrol as a part that other scenes can have too (the finale): the blocks and colliders they walk between, the guards and the drones, and their moving.
    class Patrol {
    public:
        // `blocks`: about how many crates the standing blocks of cargo are made of; `guards` and `drones`: how many walkers.
        static std::shared_ptr<Patrol> plan(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& docks, size_t blocks, size_t guards, size_t drones, const YardRegion& region = {});
        void update(SceneContext& context, double time);

    private:
        std::shared_ptr<PatrolState> state_;
        size_t answers_{0}; // what the questions found, so that the work is not thrown away
    };

} // Bench
