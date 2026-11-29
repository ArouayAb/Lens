// lens_overhead: measures what a piece of the engine costs, by the method of decision #162 (docs/profiling.md, "Overhead"): rounds of the baseline and of the variant, interleaved in one session, the mean of
// the paired differences with a confidence interval, an A/A run (the baseline against itself) for the noise floor, and the gate against the results of earlier sessions.
//
//   lens_overhead [--scenario NAME] [--rounds N] [--frames N] [--results FILE] [--no-save]
#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cmath>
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
#include "engine/assets/AssetsImpl.hpp"
#include "engine/lighting/LightRecords.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "rhi/null/NullDevice.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "engine/runtime/EngineImpl.hpp"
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
        Scenario() = default;
        Scenario(std::vector<Comparison> comparisons, std::shared_ptr<void> state) : comparisons(std::move(comparisons)), state(std::move(state)) {}
        std::vector<Comparison> comparisons;
        std::shared_ptr<void> state; // what the workloads use
        // A scenario that is run at several sizes of scene says them, one for each comparison, and the cost class the overhead has to keep to: the gate also fits the overhead against the size.
        std::vector<double> sizes;
        CostClass costClass{CostClass::Flat};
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

    // --- lights-record: what telling the choice of lights costs in Watch, against the number of lights in the scene (it must not grow: Watch is flat) ---

    constexpr size_t lightsGrid = 100;                 // lamps per row of the grid they stand in
    constexpr float lightsSpacing = 2.0f;              // metres between lamps
    constexpr float cameraStep = 0.37f;                // how far the camera moves each frame, so that lights come and go
    constexpr double cameraRange = 150.0;              // and back, over this many metres
    constexpr size_t lightSceneSizes[] = {200, 1000, 5000, 20000};

    struct LightWorld {
        Lens::Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Telemetry core;
        LightTopics topics = registerLightTopics(core);
        std::vector<LightCandidate> scratch;
        uint64_t frame{0};

        explicit LightWorld(size_t lights)
        {
            for (size_t i = 0; i < lights; ++i) {
                const Lens::EntityId lamp = scene.createEntity("Lamp");
                scene.transform(lamp).position = {static_cast<float>(i % lightsGrid) * lightsSpacing, 3.0f, static_cast<float>(i / lightsGrid) * lightsSpacing};
                scene.setPointLight(lamp, Lens::PointLight{Lens::Color{1.0f, 1.0f, 1.0f}, 2.0f, 6.0f});
            }
        }
        void frames(size_t count, bool record)
        {
            for (size_t i = 0; i < count; ++i, ++frame) {
                const double along = std::fmod(static_cast<double>(frame) * cameraStep, 2.0 * cameraRange);
                const float x = static_cast<float>(along < cameraRange ? along : 2.0 * cameraRange - along);
                core.beginFrame(frame);
                const FrameLights lights = gatherLights(scene, Lens::Vec3{x, 1.0f, 0.0f}, scratch);
                if (record) recordLightSelection(topics, scratch, lights.pointLightCount);
                core.endFrame();
            }
        }
    };

    Scenario lightsRecordScenario()
    {
        struct State {
            std::vector<std::unique_ptr<LightWorld>> worlds;
        };
        auto state = std::make_shared<State>();
        Scenario scenario;
        for (const size_t lights : lightSceneSizes) {
            state->worlds.push_back(std::make_unique<LightWorld>(lights));
            LightWorld* world = state->worlds.back().get();
            world->core.setMode(TelemetryMode::Watch);
            world->frames(1, true); // the modes take effect, and the rooms are made
            scenario.comparisons.push_back({"lights=" + std::to_string(lights), [world](size_t n) { world->frames(n, false); }, [world](size_t n) { world->frames(n, true); }});
            scenario.sizes.push_back(static_cast<double>(lights));
        }
        scenario.state = state;
        return scenario;
    }

    // --- thumbnail: the frame thumbnail (Watch) against none (Armed), in the engine's thread: the renderer's work to record the small pass and the copy, and to read the frame that came back and keep it. The GPU's own time
    // for the pass is not here (the null backend draws nothing): it is the region "Thumbnail" of the GPU timings of a real run. ---

    constexpr size_t thumbnailSceneEntities = 400; // things in the scene the renderer culls and draws
    constexpr size_t thumbnailThingsPerRow = 20;
    constexpr size_t thumbnailRingFrames = 8;

    struct ThumbnailWorld {
        Lens::Rhi::Null::NullDevice device;
        std::unique_ptr<Lens::Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Telemetry core;
        ThumbnailRing ring{thumbnailRingFrames * thumbnailBytes};
        Renderer renderer{device, *target, assets};
        uint64_t frame{0};

        explicit ThumbnailWorld(bool thumbnails)
        {
            for (size_t i = 0; i < thumbnailSceneEntities; ++i) {
                const Lens::EntityId thing = scene.createEntity("Thing");
                scene.transform(thing).position = {static_cast<float>(i % thumbnailThingsPerRow), 0.0f, -static_cast<float>(i / thumbnailThingsPerRow)};
                scene.setMesh(thing, assets.cube());
            }
            renderer.setTelemetry(core, ring);
            core.setMode(thumbnails ? TelemetryMode::Watch : TelemetryMode::Armed);
            frames(thumbnailRingFrames); // the modes take effect and the pass and its buffers are made
        }
        void frames(size_t count)
        {
            for (size_t i = 0; i < count; ++i) {
                core.beginFrame(++frame);
                renderer.drawFrame(scene);
                core.endFrame();
            }
        }
    };

    Scenario thumbnailScenario()
    {
        struct State {
            ThumbnailWorld off{false};
            ThumbnailWorld on{true};
        };
        auto state = std::make_shared<State>();
        State* s = state.get();
        return {{{"watch", [s](size_t n) { s->off.frames(n); }, [s](size_t n) { s->on.frames(n); }}}, state};
    }

#if LENS_INSPECT

    // --- inspect-modes: what a connected tool costs a running engine: Off (no server), Armed (the server and a tool that has said hello and does nothing), Watch (the same, and the mode chosen) ---

    constexpr size_t modeSceneEntities = 400; // things in the scene of each engine
    constexpr size_t modeBodies = 40;         // and some that fall, so that a frame has a physics step
    constexpr size_t thingsPerRow = 20;       // the layout of the things: a grid, one metre apart
    constexpr size_t boxesPerRow = 8;         // and of the boxes: a block, 1.2 metres apart
    constexpr float boxSpacing = 1.2f;
    constexpr float boxDropHeight = 3.0f;
    constexpr float floorSize = 40.0f;
    constexpr float floorThickness = 0.5f;
    constexpr int mostFramesToAnswer = 100000; // the engine answers the tool within a few frames: more means something is wrong, and the harness stops instead of waiting for ever

    // The smallest tool: connects to the socket, says hello as the controller, and can send one request and wait for its answer. It reads on its own thread, so that what the engine pushes never piles up.
    class IdleTool {
    public:
        explicit IdleTool(const std::string& path)
        {
            fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
            sockaddr_un address{};
            address.sun_family = AF_UNIX;
            std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
            if (fd_ < 0 || ::connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) throw std::runtime_error("the tool cannot connect to " + path);
            reader_ = std::thread([this] { read(); });
        }
        ~IdleTool()
        {
            ::shutdown(fd_, SHUT_RDWR); // the reader's read returns
            reader_.join();
            ::close(fd_);               // closed after it is done with it, so that the number cannot be another file's
        }
        IdleTool(const IdleTool&) = delete;
        IdleTool& operator=(const IdleTool&) = delete;

        void send(const std::string& line, int id)
        {
            answered_ = 0;
            wanted_ = id;
            const std::string text = line + "\n";
            if (::write(fd_, text.data(), text.size()) < 0) throw std::runtime_error("the tool cannot write");
        }
        [[nodiscard]] bool answered() const { return answered_.load() == wanted_; }

    private:
        void read()
        {
            std::string pending;
            char chunk[4096];
            for (;;) {
                const ssize_t count = ::read(fd_, chunk, sizeof(chunk));
                if (count <= 0) return;
                pending.append(chunk, static_cast<size_t>(count));
                for (size_t newline; (newline = pending.find('\n')) != std::string::npos; pending.erase(0, newline + 1)) {
                    const std::string line = pending.substr(0, newline);
                    const size_t at = line.find("\"id\":");
                    if (at != std::string::npos) answered_ = std::atoi(line.c_str() + at + 5);
                }
            }
        }

        int fd_{-1};
        std::thread reader_;
        std::atomic<int> answered_{0};
        std::atomic<int> wanted_{0};
    };

    struct ModeEngine {
        std::string folder;
        std::unique_ptr<Lens::Internal::EngineImpl> engine;
        std::unique_ptr<IdleTool> tool;

        explicit ModeEngine(bool inspected, bool watch)
        {
            Lens::EngineConfig config;
            config.headless = true;
            config.device.backend = Lens::Backend::Null;
            config.clock.fixed = true;
            std::string socket;
            if (inspected) {
                char name[] = "/tmp/lensoXXXXXX";
                folder = mkdtemp(name);
                socket = folder + "/s";
                config.inspect.socket = socket.c_str();
            }
            engine = std::make_unique<Lens::Internal::EngineImpl>(config);
            buildScene();
            if (inspected) {
                tool = std::make_unique<IdleTool>(socket);
                tool->send(R"({"id":1,"method":"hello","params":{"protocols":["1.0"],"role":"controller"}})", 1);
                runUntilAnswered();
                if (watch) {
                    tool->send(R"({"id":2,"method":"session.setInspectMode","params":{"mode":"Watch"}})", 2);
                    runUntilAnswered();
                }
            }
        }
        ~ModeEngine()
        {
            tool.reset();
            engine.reset();
            if (!folder.empty()) std::filesystem::remove_all(folder);
        }
        ModeEngine(const ModeEngine&) = delete;
        ModeEngine& operator=(const ModeEngine&) = delete;

        void buildScene()
        {
            Lens::Scene& scene = engine->scene();
            for (size_t i = 0; i < modeSceneEntities; ++i) scene.transform(scene.createEntity("thing")).position = {static_cast<float>(i % thingsPerRow), static_cast<float>(i / thingsPerRow), 0.0f};
            Lens::Collider floorShape;
            floorShape.size = {floorSize, floorThickness, floorSize};
            Lens::RigidBody floorBody;
            floorBody.type = Lens::BodyType::Static;
            const Lens::EntityId floor = scene.createEntity("floor");
            scene.setCollider(floor, floorShape);
            scene.setRigidBody(floor, floorBody);
            for (size_t i = 0; i < modeBodies; ++i) {
                const Lens::EntityId box = scene.createEntity("box");
                scene.transform(box).position = {static_cast<float>(i % boxesPerRow) * boxSpacing, boxDropHeight + static_cast<float>(i / boxesPerRow), 0.0f};
                scene.setCollider(box, Lens::Collider{});
                scene.setRigidBody(box, Lens::RigidBody{});
            }
        }
        void runUntilAnswered()
        {
            for (int guard = 0; guard < mostFramesToAnswer && !tool->answered(); ++guard) {
                engine->beginFrame();
                engine->endFrame();
            }
            if (!tool->answered()) throw std::runtime_error("the engine did not answer the tool");
        }
        void frames(size_t count)
        {
            for (size_t i = 0; i < count; ++i) {
                engine->beginFrame();
                engine->endFrame();
            }
        }
    };

    Scenario inspectModesScenario()
    {
        struct State {
            ModeEngine off{false, false};
            ModeEngine armed{true, false};
            ModeEngine watch{true, true};
        };
        auto state = std::make_shared<State>();
        State* s = state.get();
        return {{{"armed", [s](size_t n) { s->off.frames(n); }, [s](size_t n) { s->armed.frames(n); }},
                 {"watch", [s](size_t n) { s->off.frames(n); }, [s](size_t n) { s->watch.frames(n); }}},
                state};
    }

#endif // LENS_INSPECT

    const std::map<std::string, std::function<Scenario()>>& scenarios()
    {
        static const std::map<std::string, std::function<Scenario()>> all{{"telemetry-off", telemetryOffScenario}, {"stats-frame", statsFrameScenario}, {"lights-record", lightsRecordScenario}, {"thumbnail", thumbnailScenario},
#if LENS_INSPECT
                                                                                          {"inspect-modes", inspectModesScenario}
#endif
        };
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
