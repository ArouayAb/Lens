// lens_overhead: measures what a piece of the engine costs, by the method of decision #162 (docs/profiling.md, "Overhead"): rounds of the baseline and of the variant, interleaved in one session, the mean of
// the paired differences with a confidence interval, an A/A run (the baseline against itself) for the noise floor, and the gate against the results of earlier sessions.
//
//   lens_overhead [--scenario NAME] [--rounds N] [--frames N] [--results FILE] [--no-save]
#include <chrono>
#include <unistd.h>
#include <ctime>
#include <exception>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <sys/utsname.h>
#include <vector>
#include "overhead/Scenario.hpp"
#include "engine/overhead/OverheadAnalysis.hpp"
#include "engine/overhead/OverheadResults.hpp"

using namespace Lens::Internal;
using namespace Overhead;

namespace {

    constexpr size_t defaultRounds = 60;
    constexpr size_t defaultFrames = 2000;
    constexpr const char* defaultResults = "tools/baselines/overhead/results.json";

    struct Options {
        std::string scenario{"telemetry-off"};
        size_t rounds{defaultRounds};
        size_t frames{defaultFrames};
        std::string results{defaultResults};
        bool save{true};
    };

    using Clock = std::chrono::steady_clock;

    double millisecondsPerFrame(const Workload& workload, size_t frames)
    {
        const Clock::time_point start = Clock::now();
        workload(frames);
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count() / static_cast<double>(frames);
    }

    struct Rounds {
        std::vector<double> baseline;
        std::vector<double> variant;
    };

    // The two workloads take turns in each round, and which goes first alternates, so that a slow drift of the machine moves both.
    Rounds interleave(const Workload& baseline, const Workload& variant, size_t rounds, size_t frames)
    {
        Rounds measured;
        for (size_t round = 0; round < rounds; ++round) {
            const bool baselineFirst = round % 2 == 0;
            const double first = millisecondsPerFrame(baselineFirst ? baseline : variant, frames);
            const double second = millisecondsPerFrame(baselineFirst ? variant : baseline, frames);
            measured.baseline.push_back(baselineFirst ? first : second);
            measured.variant.push_back(baselineFirst ? second : first);
        }
        return measured;
    }


    std::string today()
    {
        const std::time_t now = std::time(nullptr);
        std::tm utc{};
        gmtime_r(&now, &utc);
        std::ostringstream text;
        text << std::put_time(&utc, "%Y-%m-%d");
        return text.str();
    }

    std::string machine()
    {
        utsname info{};
        if (uname(&info) != 0) return "unknown";
        return std::string(info.sysname) + " " + info.machine;
    }

    Options parse(const std::vector<std::string>& arguments)
    {
        Options options;
        for (size_t i = 0; i < arguments.size(); ++i) {
            const std::string& name = arguments[i];
            const auto value = [&]() -> const std::string& {
                if (i + 1 >= arguments.size()) throw std::invalid_argument(name + " needs a value");
                return arguments[++i];
            };
            if (name == "--scenario") options.scenario = value();
            else if (name == "--rounds") options.rounds = std::stoul(value());
            else if (name == "--frames") options.frames = std::stoul(value());
            else if (name == "--results") options.results = value();
            else if (name == "--no-save") options.save = false;
            else throw std::invalid_argument("unknown option " + name + "\nusage: lens_overhead [--scenario " + scenarioNames() + "] [--rounds N] [--frames N] [--results FILE] [--no-save]");
        }
        if (options.rounds < 2 || options.frames < 1) throw std::invalid_argument("--rounds must be at least 2 and --frames at least 1");
        return options;
    }

    int run(const Options& options)
    {
        const Scenario scenario = makeScenario(options.scenario);

        // The noise: the baseline of the first comparison against itself, in the same session.
        const Workload& same = scenario.comparisons.front().baseline;
        const Rounds aa = interleave(same, same, options.rounds, options.frames);
        const OverheadEstimate noiseRun = estimateOverhead(aa.baseline, aa.variant);
        const double noise = noiseFloor(noiseRun);
        std::cout << "A/A noise floor: " << noise << " ms per frame (mean " << noiseRun.mean << ", " << noiseRun.pairs << " rounds of " << options.frames << " frames)\n";

        std::vector<OverheadRecord> history = readOverheadResults(options.results);
        std::vector<OverheadRecord> added;
        bool regressed = false;
        std::vector<double> sizes;     // for the fit: the size of the scene of each round's difference
        std::vector<double> overheads; // and that difference
        size_t at = 0;
        for (const Comparison& comparison : scenario.comparisons) {
            const Rounds measured = interleave(comparison.baseline, comparison.variant, options.rounds, options.frames);
            const OverheadEstimate estimate = estimateOverhead(measured.baseline, measured.variant);
            const OverheadRecord record{options.scenario, comparison.mode, today(), machine(), estimate.mean, estimate.interval.low, estimate.interval.high, noise, estimate.pairs};
            std::cout << comparison.mode << ": " << estimate.mean << " ms per frame [" << estimate.interval.low << ", " << estimate.interval.high << "], " << (isMeasurable(estimate, noise) ? "measurable" : "not measurable above the noise") << '\n';
            const GateResult gate = gateAgainstHistory(record, history);
            std::cout << "  gate: " << gate.text << '\n';
            regressed = regressed || gate.regressed;
            added.push_back(record);
            if (at < scenario.sizes.size()) {
                for (size_t i = 0; i < measured.baseline.size(); ++i) {
                    sizes.push_back(scenario.sizes[at]);
                    overheads.push_back(measured.variant[i] - measured.baseline[i]);
                }
            }
            ++at;
        }
        if (!scenario.sizes.empty() && scenario.sizes.size() == scenario.comparisons.size()) {
            const ScalingFit fit = fitScaling(sizes, overheads);
            const bool fits = scalingMatches(fit, scenario.costClass);
            std::cout << "scaling: " << fit.slope << " ms per unit of size, interval [" << fit.slopeInterval.low << ", " << fit.slopeInterval.high << "]: " << (fits ? "flat enough for its class" : "GROWS with the scene, which its class does not allow") << '\n';
            const OverheadRecord record{options.scenario, "slope", today(), machine(), fit.slope, fit.slopeInterval.low, fit.slopeInterval.high, 0.0, overheads.size()};
            added.push_back(record);
            regressed = regressed || !fits;
        }
        if (options.save) {
            history.insert(history.end(), added.begin(), added.end());
            writeOverheadResults(options.results, history);
            std::cout << "saved to " << options.results << '\n';
        }
        return regressed ? 1 : 0;
    }

} // namespace

int main(int argc, char** argv)
{
    try {
        return run(parse(std::vector<std::string>(argv + 1, argv + argc)));
    } catch (const std::exception& error) {
        std::cerr << "lens_overhead: " << error.what() << '\n';
        return 2;
    }
}
