#if LENS_INSPECT

#include "overhead/Scenario.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "engine/runtime/EngineImpl.hpp"
#include "engine/telemetry/Telemetry.hpp"

using namespace Lens::Internal;

namespace Overhead {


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

} // Overhead

#endif // LENS_INSPECT
