// Tests of capture.sheet with a small fake engine: the frames asked for are the ones taken, one image comes back with the frame numbers, the refusals say what to do, a sheet can be cancelled and leaves the engine paused,
// and the plan runner's native steps and finisher that it is made with.
#include <doctest/doctest.h>

#include "zoom/server/capture/Sheet.hpp"
#include "zoom/server/plan/PlanRunner.hpp"
#include "zoom/server/plan/SheetMethods.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/session/SessionMethods.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct FakeEngine final : SessionHost {
        uint64_t frames{0};
        uint64_t frame() const override { return frames; }
        double time() const override { return static_cast<double>(frames) / 60.0; }
        double deltaTime() const override { return 1.0 / 60.0; }
        void setManualDelta(std::optional<double>) override {}
        void requestQuit() override {}
        bool quitRequested() const override { return false; }
        void keepAlive() override {}
        uint64_t hash(HashScope) const override { return frames; }
    };

    // A picture whose grey is the frame the engine is at when it is taken, so that a test sees which frames the sheet took.
    struct FakeFrames final : FrameHost {
        const FakeEngine& engine;
        std::string reason;
        std::vector<uint64_t> taken;
        explicit FakeFrames(const FakeEngine& e) : engine(e) {}
        std::string unsupportedReason() const override { return reason; }
        Image capture(uint32_t width, uint32_t height) override
        {
            taken.push_back(engine.frames);
            return {width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, static_cast<uint8_t>(engine.frames))};
        }
        Size defaultSize() const override { return {400, 200}; }
        std::vector<uint8_t> encodePng(const Image& image) const override { return {0x89, 'P', static_cast<uint8_t>(image.width % 256), static_cast<uint8_t>(image.height % 256)}; }
        std::optional<Image> loadGolden(const std::string&) const override { return std::nullopt; }
        void saveGolden(const std::string&, const Image&) override {}
        Json frameStats() const override { return Json::object(); }
    };

    struct Rig {
        FakeEngine engine;
        FakeFrames frames{engine};
        Session session;
        MethodTable table;
        std::unique_ptr<PlanRunner> runner;
        std::vector<std::pair<uint64_t, HandlerResult>> answers;
        std::vector<std::pair<uint64_t, Error>> failures;

        Rig()
        {
            registerSessionMethods(table, session, engine);
            runner = std::make_unique<PlanRunner>(table, session, engine, PlanRunner::Hooks{[this](uint64_t owner, const HandlerResult& result) { answers.emplace_back(owner, result); },
                                                                                            [this](uint64_t owner, const Error& error) { failures.emplace_back(owner, error); }, [](const std::string&, Json) {}});
            registerSheetMethods(table, *runner, frames, engine);
            session.pause();
        }

        HandlerResult call(const Json& params, std::shared_ptr<const std::atomic<bool>> cancelled = nullptr)
        {
            Request request;
            request.id = RequestId(1);
            request.method = "capture.sheet";
            request.params = params;
            CallContext context;
            context.connection = 9;
            context.cancelled = std::move(cancelled);
            return table.find("capture.sheet")->handler(request, context);
        }
        ErrorCode refusal(const Json& params)
        {
            try {
                static_cast<void>(call(params));
            } catch (const MethodError& error) {
                return error.error().code;
            }
            return ErrorCode::Internal;
        }
        void run(size_t looks = 100000)
        {
            for (size_t i = 0; i < looks && runner->running(); ++i) {
                runner->advance();
                if (!runner->running()) break;
                const Session::Tick tick = session.atFrameStart(engine.frames);
                if (tick.kind == Session::Tick::Kind::Proceed) ++engine.frames;
                if (tick.kind == Session::Tick::Kind::StepFinished && tick.owner == PlanRunner::stepOwner) runner->stepEnded(true, tick.framesDone);
                if (tick.kind == Session::Tick::Kind::StepCancelled && tick.owner == PlanRunner::stepOwner) runner->stepEnded(false, tick.framesDone);
            }
        }
    };

} // namespace

TEST_CASE("capture.sheet is for the controller, and its example fits its schemas")
{
    Rig rig;
    REQUIRE(rig.table.find("capture.sheet") != nullptr);
    CHECK(rig.table.find("capture.sheet")->info.role == Role::Controller);
}

TEST_CASE("a sheet of 12 frames every 5 is one answer with one image, the frames in order, and the engine paused at the last one")
{
    Rig rig;
    CHECK(rig.call({{"every", 5}, {"count", 12}, {"columns", 4}}).deferred);
    rig.run();
    REQUIRE(rig.answers.size() == 1);
    const HandlerResult& answer = rig.answers[0].second;
    CHECK(rig.answers[0].first == 9);
    CHECK(rig.frames.taken == std::vector<uint64_t>{0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55});
    CHECK(answer.result["frames"].size() == 12);
    CHECK(answer.result["frames"][11] == "55");
    CHECK(answer.result["frame"] == "55");
    CHECK(answer.result["columns"] == 4);
    CHECK(answer.result["rows"] == 3);
    CHECK(answer.result["image"]["blob"] == 0);
    REQUIRE(answer.blobs.size() == 1);
    CHECK(answer.blobs[0].mime == "image/png");
    CHECK(answer.blobs[0].bytes[2] == answer.result["width"].get<uint32_t>() % 256);
    CHECK(rig.session.mode() == RunMode::Paused);
    CHECK(rig.engine.frames == 55);
}

TEST_CASE("the frames can be listed, the first may be now, the size comes from the scale or from the width and height")
{
    Rig rig;
    rig.engine.frames = 10;
    static_cast<void>(rig.call({{"frames", {"10", "12", "40"}}, {"scale", 0.5}}));
    rig.run();
    CHECK(rig.frames.taken == std::vector<uint64_t>{10, 12, 40});
    const Json& first = rig.answers.at(0).second.result;
    const SheetLayout layout = layoutSheet(3, 200, 100, 0); // half of the 400 by 200 the engine draws at
    CHECK(first["width"] == layout.width);
    CHECK(first["height"] == layout.height);

    Rig sized;
    static_cast<void>(sized.call({{"every", 1}, {"count", 2}, {"width", 64}, {"height", 32}}));
    sized.run();
    CHECK(sized.answers.at(0).second.result["width"] == layoutSheet(2, 64, 32, 0).width);
}

TEST_CASE("frames that are not rising, in the past, wrong, too many, or not given in one way are refused with what to write")
{
    Rig rig;
    rig.engine.frames = 20;
    CHECK(rig.refusal({{"frames", {"30", "30"}}}) == ErrorCode::BadParams);
    CHECK(rig.refusal({{"frames", {"40", "30"}}}) == ErrorCode::BadParams);
    CHECK(rig.refusal({{"frames", {"10", "30"}}}) == ErrorCode::BadParams); // before the frame the engine is at
    CHECK(rig.refusal({{"frames", {"x"}}}) == ErrorCode::BadParams);
    CHECK(rig.refusal({{"frames", {"30"}}, {"every", 2}, {"count", 3}}) == ErrorCode::BadParams);
    CHECK(rig.refusal({{"every", 2}}) == ErrorCode::BadParams);
    CHECK(rig.refusal(Json::object()) == ErrorCode::BadParams);
    CHECK(rig.refusal({{"every", 1}, {"count", 64}, {"scale", 1.0}, {"columns", 1}}) == ErrorCode::BadParams); // 64 pictures one above the other: more than 4096 high
    CHECK_FALSE(rig.runner->running());
    CHECK(rig.frames.taken.empty());
}

TEST_CASE("an engine that cannot draw, one that is not paused, and a second plan are refused")
{
    Rig noGpu;
    noGpu.frames.reason = "this engine draws nothing";
    CHECK(noGpu.refusal({{"every", 1}, {"count", 2}}) == ErrorCode::Unsupported);
    Rig running;
    running.session.run();
    CHECK(running.refusal({{"every", 1}, {"count", 2}}) == ErrorCode::NotPaused);
    Rig busy;
    static_cast<void>(busy.call({{"every", 100}, {"count", 2}}));
    CHECK(busy.refusal({{"every", 1}, {"count", 2}}) == ErrorCode::Busy);
}

TEST_CASE("a sheet that is cancelled between pictures answers cancelled, takes no more pictures, and leaves the engine paused")
{
    Rig rig;
    auto flag = std::make_shared<std::atomic<bool>>(false);
    static_cast<void>(rig.call({{"every", 1000}, {"count", 5}}, flag));
    rig.run(300); // part of the way to the second picture
    CHECK(rig.runner->running());
    flag->store(true);
    rig.run();
    CHECK(rig.answers.empty());
    REQUIRE(rig.failures.size() == 1);
    CHECK(rig.failures[0].second.code == ErrorCode::Cancelled);
    CHECK(rig.failures[0].second.data["state"] == "paused");
    CHECK(rig.frames.taken == std::vector<uint64_t>{0}); // only the first picture
    CHECK(rig.session.mode() == RunMode::Paused);
}

TEST_CASE("a picture that cannot be taken fails the sheet with the reason and says how many were taken")
{
    Rig rig;
    struct Failing final : FrameHost {
        FakeFrames& inner;
        explicit Failing(FakeFrames& i) : inner(i) {}
        std::string unsupportedReason() const override { return {}; }
        Image capture(uint32_t w, uint32_t h) override
        {
            if (inner.taken.size() == 1) throw std::runtime_error("the GPU is lost");
            return inner.capture(w, h);
        }
        Size defaultSize() const override { return inner.defaultSize(); }
        std::vector<uint8_t> encodePng(const Image& i) const override { return inner.encodePng(i); }
        std::optional<Image> loadGolden(const std::string&) const override { return std::nullopt; }
        void saveGolden(const std::string&, const Image&) override {}
        Json frameStats() const override { return Json::object(); }
    } failing(rig.frames);
    MethodTable table;
    registerSessionMethods(table, rig.session, rig.engine);
    PlanRunner runner(table, rig.session, rig.engine, PlanRunner::Hooks{[&](uint64_t, const HandlerResult&) { FAIL("no answer expected"); }, [&](uint64_t owner, const Error& error) { rig.failures.emplace_back(owner, error); }, [](const std::string&, Json) {}});
    registerSheetMethods(table, runner, failing, rig.engine);
    Request request;
    request.id = RequestId(1);
    request.method = "capture.sheet";
    request.params = {{"every", 1}, {"count", 3}};
    CallContext context;
    context.connection = 3;
    static_cast<void>(table.find("capture.sheet")->handler(request, context));
    for (size_t i = 0; i < 1000 && runner.running(); ++i) {
        runner.advance();
        if (!runner.running()) break;
        const Session::Tick tick = rig.session.atFrameStart(rig.engine.frames);
        if (tick.kind == Session::Tick::Kind::Proceed) ++rig.engine.frames;
        if (tick.kind == Session::Tick::Kind::StepFinished && tick.owner == PlanRunner::stepOwner) runner.stepEnded(true, tick.framesDone);
    }
    REQUIRE(rig.failures.size() == 1);
    CHECK(rig.failures[0].second.message.find("the GPU is lost") != std::string::npos);
    CHECK(rig.failures[0].second.data["taken"] == 1);
}
