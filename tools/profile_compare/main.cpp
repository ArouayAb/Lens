// lens_profile_compare: compares two profiles saved with --profile-out and fails when the current one is slower. See docs/profiling.md.
#include <exception>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "engine/profiling/ProfileCompare.hpp"

int main(int argc, char** argv)
{
    using namespace Lens::Internal;
    std::vector<std::string> arguments(argv + 1, argv + argc);
    try {
        const CompareArguments parsed = parseCompareArguments(arguments);
        if (parsed.help) {
            std::cout << compareUsage();
            return 0;
        }
        const nlohmann::json baseline = readSummary(parsed.baseline);
        const nlohmann::json current = readSummary(parsed.current);
        const Comparison comparison = compareSummaries(baseline, current, parsed.options);
        std::cout << formatComparison(comparison, parsed.options);
        if (parsed.options.strictSetup && (comparison.setupDiffers || comparison.machineDiffers)) return 3;
        return comparison.regressed ? 1 : 0;
    } catch (const std::invalid_argument& error) {
        std::cerr << error.what() << "\n\n" << compareUsage();
        return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
