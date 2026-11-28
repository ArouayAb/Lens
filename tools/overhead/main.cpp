// lens_overhead: measures what a piece of the engine costs, by the method of decision #162 (docs/profiling.md, "Overhead"): rounds of the baseline and of the variant, interleaved in one session, the mean of
// the paired differences with a confidence interval, an A/A run (the baseline against itself) for the noise floor, and the gate against the results of earlier sessions.
//
//   lens_overhead [--scenario NAME] [--rounds N] [--frames N] [--results FILE] [--no-save]
#include <chrono>
#include <ctime>
#include <exception>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <sys/utsname.h>
#include <vector>
#include "engine/overhead/OverheadAnalysis.hpp"
#include "engine/overhead/OverheadResults.hpp"
#include "backends/DeviceFactory.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "engine/tools/StatsRecorder.hpp"

using namespace Lens::Internal;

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
    using Workload = std::function<void(size_t frames)>; // runs this many frames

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

    // A comparison of two workloads, and what they share so that it lives as long as they do.
    struct Comparison {
        std::string mode;
        Workload baseline;
        Workload variant;
    };
    struct Scenario {
        std::vector<Comparison> comparisons;
        std::shared_ptr<void> state; // what the workloads use
    };

    // --- telemetry-off: what the topics of the telemetry core cost while they are Off ---

    constexpr size_t topicsPerFrame = 100;     // topics tested in a frame
    constexpr size_t workPerFrame = 2000;      // the arithmetic of a frame, so that the branches are a share of something
    constexpr size_t framesBeforeSwitchOff = 200;

    volatile double workSink = 0.0;

    void frameWork()
    {
        double x = 1.0;
        for (size_t i = 0; i < workPerFrame; ++i) x = x * 1.0000001 + 0.5;
        workSink = x;
    }

    struct TopicSet {
        Telemetry telemetry;
        std::vector<Topic*> topics;
        TopicSet()
        {
            for (size_t i = 0; i < topicsPerFrame; ++i) topics.push_back(&telemetry.topics().add({"bench.t" + std::to_string(i), SignalKind::Metric, "bench", TelemetryMode::Watch, false}));
        }
        void frames(size_t count, bool emit)
        {
            for (size_t frame = 0; frame < count; ++frame) {
                telemetry.beginFrame(frame);
                frameWork();
                if (emit) {
                    for (Topic* topic : topics) LENS_METRIC(*topic, 1.0);
                }
                telemetry.endFrame();
            }
        }
    };

    // Off against no topics at all, and a topic set that was Watch for a while and is Off again against one that never was.
    Scenario telemetryOffScenario()
    {
        struct State {
            TopicSet bare, never, restored;
        };
        auto state = std::make_shared<State>();
        state->restored.telemetry.setMode(TelemetryMode::Watch);
        state->restored.frames(framesBeforeSwitchOff, true);
        state->restored.telemetry.setMode(TelemetryMode::Off);
        state->restored.frames(1, true);
        State* s = state.get();
        return {{{"off", [s](size_t n) { s->bare.frames(n, false); }, [s](size_t n) { s->never.frames(n, true); }},
                 {"restored", [s](size_t n) { s->never.frames(n, true); }, [s](size_t n) { s->restored.frames(n, true); }}},
                state};
    }

    // --- stats-frame: what the statistics cost a frame (#176): a frame that records them against one that only counts it ---

    FrameFigures sampleFigures()
    {
        FrameFigures figures;
        figures.drawn.drawCalls = 400;
        figures.drawn.triangles = 120000;
        figures.drawn.acquireMs = 1.0;
        figures.drawn.recordMs = 0.3;
        figures.drawn.presentMs = 0.2;
        constexpr const char* passNames[] = {"Shadows", "Scene", "Tone mapping", "Overlay"};
        for (const char* name : passNames) {
            RenderStats::Pass& pass = figures.drawn.passes[figures.drawn.passCount++];
            pass.name = name; // a string literal: the pass keeps the pointer
            pass.count = {100, 30000, 120, 100};
        }
        figures.entities = 1000;
        figures.meshes = 40;
        figures.materials = 12;
        return figures;
    }

    Scenario statsFrameScenario()
    {
        struct State {
            std::unique_ptr<Lens::Rhi::Device> device = Lens::Backends::createDevice(Lens::Rhi::BackendKind::Null, {});
            Telemetry core;
            StatsRecorder recorder{*device, core};
            FrameFigures figures = sampleFigures();
            void frames(size_t count, bool collect)
            {
                for (size_t frame = 0; frame < count; ++frame) {
                    core.beginFrame(frame);
                    frameWork();
                    recorder.addFrameTime(16.0);
                    recorder.frameFinished(collect, figures);
                    core.endFrame();
                }
            }
        };
        auto state = std::make_shared<State>();
        State* s = state.get();
        return {{{"collect", [s](size_t n) { s->frames(n, false); }, [s](size_t n) { s->frames(n, true); }}}, state};
    }

    const std::map<std::string, std::function<Scenario()>>& scenarios()
    {
        static const std::map<std::string, std::function<Scenario()>> all{{"telemetry-off", telemetryOffScenario}, {"stats-frame", statsFrameScenario}};
        return all;
    }

    std::string scenarioNames()
    {
        std::string names;
        for (const auto& entry : scenarios()) names += (names.empty() ? "" : ", ") + entry.first;
        return names;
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
        const auto found = scenarios().find(options.scenario);
        if (found == scenarios().end()) throw std::invalid_argument("unknown scenario " + options.scenario + " (there is: " + scenarioNames() + ")");
        const Scenario scenario = found->second();

        // The noise: the baseline of the first comparison against itself, in the same session.
        const Workload& same = scenario.comparisons.front().baseline;
        const Rounds aa = interleave(same, same, options.rounds, options.frames);
        const OverheadEstimate noiseRun = estimateOverhead(aa.baseline, aa.variant);
        const double noise = noiseFloor(noiseRun);
        std::cout << "A/A noise floor: " << noise << " ms per frame (mean " << noiseRun.mean << ", " << noiseRun.pairs << " rounds of " << options.frames << " frames)\n";

        std::vector<OverheadRecord> history = readOverheadResults(options.results);
        std::vector<OverheadRecord> added;
        bool regressed = false;
        for (const Comparison& comparison : scenario.comparisons) {
            const Rounds measured = interleave(comparison.baseline, comparison.variant, options.rounds, options.frames);
            const OverheadEstimate estimate = estimateOverhead(measured.baseline, measured.variant);
            const OverheadRecord record{options.scenario, comparison.mode, today(), machine(), estimate.mean, estimate.interval.low, estimate.interval.high, noise, estimate.pairs};
            std::cout << comparison.mode << ": " << estimate.mean << " ms per frame [" << estimate.interval.low << ", " << estimate.interval.high << "], " << (isMeasurable(estimate, noise) ? "measurable" : "not measurable above the noise") << '\n';
            const GateResult gate = gateAgainstHistory(record, history);
            std::cout << "  gate: " << gate.text << '\n';
            regressed = regressed || gate.regressed;
            added.push_back(record);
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
