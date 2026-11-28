#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Bench {

    // The making of a scene's world as a list of steps, so that the runner can do one step and draw a frame (a loading screen that moves) instead of making everything before the first frame. A step has
    // a label for the screen and a weight, the share of the whole it takes: a ship is worth more than a barrel.
    class BuildPlan {
    public:
        struct Step {
            std::string label;
            double weight;
            std::function<void()> work;
        };

        void add(std::string label, std::function<void()> work, double weight = 1.0);

        [[nodiscard]] size_t count() const { return steps_.size(); }
        [[nodiscard]] bool done() const { return next_ >= steps_.size(); }
        // The label of the step that will run next (the last one's when none is left).
        [[nodiscard]] const std::string& nextLabel() const;

        // Runs the next step. Returns false when there was none.
        bool runNext();

        // How much of the weight is done, from 0 to 1 (1 for a plan with no steps).
        [[nodiscard]] double fraction() const;

        // Runs every step that is left, one after the other (tests, and scenes that are made without a screen).
        void runAll();

        void clear();

    private:
        std::vector<Step> steps_;
        size_t next_{0};
        double doneWeight_{0.0};
        double totalWeight_{0.0};
    };

} // Bench
