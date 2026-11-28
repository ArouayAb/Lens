#include "BuildPlan.hpp"

#include <algorithm>

namespace Bench {

    void BuildPlan::add(std::string label, std::function<void()> work, double weight)
    {
        weight = std::max(weight, 0.0);
        totalWeight_ += weight;
        steps_.push_back({std::move(label), weight, std::move(work)});
    }

    const std::string& BuildPlan::nextLabel() const
    {
        static const std::string none;
        if (steps_.empty()) return none;
        return steps_[std::min(next_, steps_.size() - 1)].label;
    }

    bool BuildPlan::runNext()
    {
        if (done()) return false;
        Step& step = steps_[next_];
        if (step.work) step.work();
        doneWeight_ += step.weight;
        ++next_;
        return true;
    }

    double BuildPlan::fraction() const
    {
        if (steps_.empty() || totalWeight_ <= 0.0) return 1.0;
        return std::clamp(doneWeight_ / totalWeight_, 0.0, 1.0);
    }

    void BuildPlan::runAll()
    {
        while (runNext()) {
        }
    }

    void BuildPlan::clear()
    {
        steps_.clear();
        next_ = 0;
        doneWeight_ = 0.0;
        totalWeight_ = 0.0;
    }

} // Bench
