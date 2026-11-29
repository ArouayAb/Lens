#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "engine/overhead/OverheadAnalysis.hpp"

// What the harness (main.cpp) and the scenarios share: a scenario is a list of comparisons of a baseline workload and a variant of it, run one after the other by the harness. Each scenario is in a file of its own in this
// folder, with the function that makes it; adding one is adding a file, a line in Scenarios.cpp and the file in tools/CMakeLists.txt.
namespace Overhead {

    using Workload = std::function<void(size_t frames)>; // runs this many frames

    // A comparison of two workloads, and what they share so that it lives as long as they do.
    struct Comparison {
        std::string mode;
        Workload baseline;
        Workload variant;
    };

    struct Scenario {
        Scenario() = default;
        Scenario(std::vector<Comparison> comparisons, std::shared_ptr<void> state) : comparisons(std::move(comparisons)), state(std::move(state)) {}
        std::vector<Comparison> comparisons;
        std::shared_ptr<void> state; // what the workloads use
        // A scenario that is run at several sizes of scene says them, one for each comparison, and the cost class the overhead has to keep to: the gate also fits the overhead against the size.
        std::vector<double> sizes;
        Lens::Internal::CostClass costClass{Lens::Internal::CostClass::Flat};
    };

    // The arithmetic of a frame that the scenarios without an engine do, so that what is measured is a share of something.
    void frameWork();

    // The scenario of that name (see scenarioNames), made when it is asked for. Throws std::invalid_argument for a name that is not one.
    [[nodiscard]] Scenario makeScenario(const std::string& name);
    // The names, comma separated, for the help text and the error.
    [[nodiscard]] std::string scenarioNames();

    Scenario telemetryOffScenario();
    Scenario statsFrameScenario();
    Scenario lightsRecordScenario();
    Scenario thumbnailScenario();
#if LENS_INSPECT
    Scenario inspectModesScenario();
#endif

} // Overhead
