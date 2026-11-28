// Tests of Telemetry: the modes taking effect at a frame boundary, the work that does and does not grow with the scene, the cap on memory over a long run, an escalation after a hitch, and the sinks.
#include <doctest/doctest.h>

#include <algorithm>
#include <vector>
#include "engine/profiling/HitchDetector.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens::Internal;

namespace {

    constexpr TelemetryLimits smallLimits{256 * sizeof(Signal), 32, 10};

    // Keeps a copy of every frame it is given: the number of the frame and how many signals it had.
    class CopyingSink final : public Sink {
    public:
        std::vector<uint64_t> frames;
        std::vector<size_t> sizes;
        void frameEnded(const FrameStore::FrameView& frame) override
        {
            frames.push_back(frame.frame());
            sizes.push_back(frame.size());
        }
    };

    void runFrame(Telemetry& telemetry, uint64_t frame)
    {
        telemetry.beginFrame(frame);
        telemetry.endFrame();
    }

    size_t signalsOfLastFrame(const Telemetry& telemetry)
    {
        return telemetry.store().frameAt(telemetry.store().frameCount() - 1).size();
    }

} // namespace

TEST_CASE("everything is Off until the engine's mode says otherwise")
{
    Telemetry telemetry(smallLimits);
    Topic& topic = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    telemetry.beginFrame(1);
    LENS_METRIC(topic, 1.0);
    telemetry.endFrame();
    CHECK(telemetry.mode() == TelemetryMode::Off);
    CHECK_FALSE(topic.on());
    CHECK(signalsOfLastFrame(telemetry) == 0);
}

TEST_CASE("a change of mode takes effect at the next frame, never in the middle of one")
{
    Telemetry telemetry(smallLimits);
    Topic& topic = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    telemetry.beginFrame(1);
    telemetry.setMode(TelemetryMode::Watch); // in the middle of the frame
    CHECK_FALSE(topic.on());
    LENS_METRIC(topic, 1.0);
    telemetry.endFrame();
    CHECK(signalsOfLastFrame(telemetry) == 0);
    CHECK_FALSE(topic.on());
    telemetry.beginFrame(2);
    CHECK(topic.mode() == TelemetryMode::Watch);
    LENS_METRIC(topic, 1.0);
    telemetry.endFrame();
    CHECK(signalsOfLastFrame(telemetry) == 1);
    telemetry.beginFrame(3);
    telemetry.setMode(TelemetryMode::Off);
    CHECK(topic.on()); // still on for the frame that is running
    telemetry.endFrame();
    runFrame(telemetry, 4);
    CHECK_FALSE(topic.on());
}

TEST_CASE("a pin takes effect at the next frame and a pin on an unknown topic is refused")
{
    Telemetry telemetry(smallLimits);
    Topic& topic = telemetry.topics().add({"a.one", SignalKind::Metric, "test", TelemetryMode::Deep, false});
    CHECK(telemetry.pinTopic("a.one", TelemetryMode::Armed));
    CHECK_FALSE(telemetry.pinTopic("nope", TelemetryMode::Armed));
    CHECK_FALSE(topic.on());
    runFrame(telemetry, 1);
    CHECK(topic.mode() == TelemetryMode::Armed); // the engine's mode is Off, the pin wins
    CHECK(telemetry.unpinTopic("a.one"));
    runFrame(telemetry, 2);
    CHECK_FALSE(topic.on());
}

TEST_CASE("in Watch the work does not grow with the scene, only Deep pays for each object")
{
    // A scene of N objects: the cheap topic says how many there are (one number), the deep one says something of each (N records).
    for (const uint64_t objects : {10ull, 1000ull, 100000ull}) {
        Telemetry telemetry({4096 * sizeof(Signal), 8, 10});
        Topic& count = telemetry.topics().add({"scene.objects", SignalKind::Metric, "test", TelemetryMode::Watch, false});
        Topic& each = telemetry.topics().add({"scene.object", SignalKind::Record, "test", TelemetryMode::Deep, false});
        uint64_t recordLambdaCalls = 0;
        const auto emitScene = [&](uint64_t frame) {
            telemetry.beginFrame(frame);
            LENS_METRIC(count, static_cast<double>(objects));
            for (uint64_t id = 0; id < objects; ++id) {
                LENS_RECORD(each, [&] {
                    ++recordLambdaCalls;
                    return RecordFields{id, {}};
                });
            }
            telemetry.endFrame();
        };
        telemetry.setMode(TelemetryMode::Watch);
        emitScene(1);
        CHECK(signalsOfLastFrame(telemetry) == 1);
        CHECK(recordLambdaCalls == 0); // the work of the deep topic was not done at all
        telemetry.setMode(TelemetryMode::Deep);
        emitScene(2);
        CHECK(recordLambdaCalls == objects);
        CHECK(signalsOfLastFrame(telemetry) == 1 + std::min<uint64_t>(objects, RecordTracker::maxSubjects));
    }
}

TEST_CASE("a long run never passes the byte cap, and the frames that remain are the newest")
{
    const TelemetryLimits limits{256 * sizeof(Signal), 32, 10};
    Telemetry telemetry(limits);
    Topic& metric = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    Topic& record = telemetry.topics().add({"lights.kept", SignalKind::Record, "test", TelemetryMode::Armed, false});
    telemetry.setMode(TelemetryMode::Deep);
    const size_t cap = telemetry.store().byteCapacity();
    CHECK(cap <= limits.storeBytes);
    for (uint64_t frame = 1; frame <= 30000; ++frame) {
        telemetry.beginFrame(frame);
        for (int i = 0; i < 5; ++i) LENS_METRIC(metric, static_cast<double>(i));
        LENS_RECORD(record, [&] { return RecordFields{frame % 40, {static_cast<float>(frame % 3), 0, 0, 0}}; });
        telemetry.endFrame();
        REQUIRE(telemetry.store().byteCapacity() == cap);
    }
    CHECK(telemetry.store().frameCount() <= limits.storedFrames);
    CHECK(telemetry.store().frameAt(telemetry.store().frameCount() - 1).frame() == 30000);
    CHECK(telemetry.store().frameAt(0).frame() > 30000 - 32); // the oldest are the ones that went
}

TEST_CASE("a hitch turns the topics that escalate to Deep for K frames, and then back")
{
    Telemetry telemetry(smallLimits);
    Topic& detail = telemetry.topics().add({"lights.each", SignalKind::Record, "test", TelemetryMode::Deep, true});
    Topic& other = telemetry.topics().add({"lights.other", SignalKind::Record, "test", TelemetryMode::Deep, false});
    Topic& cheap = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Watch, false});
    telemetry.setMode(TelemetryMode::Watch);

    constexpr uint32_t escalatedFrames = 5;
    HitchDetector detector;
    detector.setThreshold(20.0);
    uint64_t frame = 1;
    std::vector<bool> detailOn;
    constexpr uint64_t hitchFrame = HitchDetector::warmupFrames + 10; // the detector finds none while it warms up
    for (; frame <= hitchFrame + 20; ++frame) {
        const double frameMs = frame == hitchFrame ? 45.0 : 16.0;
        telemetry.beginFrame(frame);
        detailOn.push_back(detail.on());
        CHECK_FALSE(other.on());
        CHECK(cheap.mode() == TelemetryMode::Watch);
        telemetry.endFrame();
        if (detector.check(frameMs)) telemetry.escalate(escalatedFrames);
    }
    // The frames after the hitch are escalated, for escalatedFrames of them, and then it is back to Watch (detailOn[i] is the frame i + 1).
    for (size_t i = 0; i < detailOn.size(); ++i) CHECK(detailOn[i] == (i >= hitchFrame && i < hitchFrame + escalatedFrames));
}

TEST_CASE("an escalation of one frame lasts one frame, asking again starts the count again, and nothing is escalated while the engine is Off")
{
    Telemetry telemetry(smallLimits);
    Topic& detail = telemetry.topics().add({"lights.each", SignalKind::Record, "test", TelemetryMode::Deep, true});
    telemetry.escalate(3);
    runFrame(telemetry, 1);
    CHECK_FALSE(detail.on());
    CHECK(telemetry.escalationFramesLeft() == 0);
    telemetry.setMode(TelemetryMode::Watch);
    telemetry.escalate(1);
    runFrame(telemetry, 2);
    CHECK(detail.deep());
    runFrame(telemetry, 3);
    CHECK_FALSE(detail.on());
    telemetry.escalate(2);
    runFrame(telemetry, 4);
    telemetry.escalate(2); // again: two more from here
    runFrame(telemetry, 5);
    CHECK(detail.deep());
    runFrame(telemetry, 6);
    CHECK(detail.deep());
    runFrame(telemetry, 7);
    CHECK_FALSE(detail.on());
    telemetry.escalate(0); // asking for none does nothing
    runFrame(telemetry, 8);
    CHECK_FALSE(detail.on());
}

TEST_CASE("a sink is given every finished frame, in order, with all its signals")
{
    Telemetry telemetry(smallLimits);
    Topic& topic = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    telemetry.setMode(TelemetryMode::Armed);
    CopyingSink sink;
    telemetry.addSink(sink);
    for (uint64_t frame = 1; frame <= 3; ++frame) {
        telemetry.beginFrame(frame);
        for (uint64_t i = 0; i < frame; ++i) LENS_METRIC(topic, 1.0);
        telemetry.endFrame();
    }
    CHECK(sink.frames == std::vector<uint64_t>{1, 2, 3});
    CHECK(sink.sizes == std::vector<size_t>{1, 2, 3});
}

TEST_CASE("a sink added in the middle of a frame sees whole frames only: it starts with the next one")
{
    Telemetry telemetry(smallLimits);
    Topic& topic = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    telemetry.setMode(TelemetryMode::Armed);
    CopyingSink sink;
    telemetry.beginFrame(1);
    LENS_METRIC(topic, 1.0);
    telemetry.addSink(sink);
    LENS_METRIC(topic, 2.0);
    telemetry.endFrame();
    CHECK(sink.frames.empty());
    CHECK(telemetry.sinkCount() == 1);
    telemetry.beginFrame(2);
    LENS_METRIC(topic, 1.0);
    telemetry.endFrame();
    CHECK(sink.frames == std::vector<uint64_t>{2});
    CHECK(sink.sizes == std::vector<size_t>{1});
}

TEST_CASE("a sink removed in the middle of a frame gets nothing more, not even the end of that frame")
{
    Telemetry telemetry(smallLimits);
    CopyingSink sink;
    telemetry.addSink(sink);
    runFrame(telemetry, 1);
    telemetry.beginFrame(2);
    telemetry.removeSink(sink);
    telemetry.endFrame();
    runFrame(telemetry, 3);
    CHECK(sink.frames == std::vector<uint64_t>{1});
    CHECK(telemetry.sinkCount() == 0);
}

TEST_CASE("a sink removed before its first frame never gets one, and removing a sink that is not there does nothing")
{
    Telemetry telemetry(smallLimits);
    CopyingSink sink;
    CopyingSink stranger;
    telemetry.addSink(sink);
    telemetry.removeSink(sink);
    telemetry.removeSink(stranger);
    runFrame(telemetry, 1);
    CHECK(sink.frames.empty());
}

TEST_CASE("a sink may remove itself, or another sink, while it is being called")
{
    Telemetry telemetry(smallLimits);
    CopyingSink last;
    struct Remover final : Sink {
        Telemetry* telemetry;
        Sink* other;
        int calls = 0;
        void frameEnded(const FrameStore::FrameView&) override
        {
            ++calls;
            telemetry->removeSink(*this);
            telemetry->removeSink(*other);
        }
    } remover;
    remover.telemetry = &telemetry;
    remover.other = &last;
    CopyingSink first;
    telemetry.addSink(first);
    telemetry.addSink(remover);
    telemetry.addSink(last);
    runFrame(telemetry, 1);
    runFrame(telemetry, 2);
    CHECK(remover.calls == 1);
    CHECK(first.frames.size() == 2);
    CHECK(last.frames.empty()); // removed before its turn
    CHECK(telemetry.sinkCount() == 1);
}

TEST_CASE("the same sink twice is refused, and so is a sink over the limit")
{
    Telemetry telemetry(smallLimits);
    CopyingSink sink;
    telemetry.addSink(sink);
    CHECK_THROWS_AS(telemetry.addSink(sink), std::invalid_argument);
    runFrame(telemetry, 1);
    CHECK_THROWS_AS(telemetry.addSink(sink), std::invalid_argument); // also once it is active
    std::vector<CopyingSink> more(Telemetry::maxSinks);
    for (size_t i = 0; i < Telemetry::maxSinks - 1; ++i) telemetry.addSink(more[i]);
    CHECK_THROWS_WITH_AS(telemetry.addSink(more.back()), doctest::Contains("sinks"), std::invalid_argument);
    CHECK(telemetry.sinkCount() == Telemetry::maxSinks);
}

TEST_CASE("a frame that was never begun is not delivered, and ending twice delivers once")
{
    Telemetry telemetry(smallLimits);
    CopyingSink sink;
    telemetry.addSink(sink);
    telemetry.endFrame();
    telemetry.beginFrame(1);
    telemetry.endFrame();
    telemetry.endFrame();
    CHECK(sink.frames == std::vector<uint64_t>{1});
}

TEST_CASE("the limits are checked: no frames, no room, and a snapshot that never comes are refused")
{
    CHECK_THROWS_AS(Telemetry({256 * sizeof(Signal), 0, 10}), std::invalid_argument);
    CHECK_THROWS_AS(Telemetry({sizeof(Signal), 4, 10}), std::invalid_argument);
    CHECK_THROWS_AS(Telemetry({256 * sizeof(Signal), 4, 0}), std::invalid_argument);
}

TEST_CASE("a record topic stores a snapshot every snapshotEveryFrames frames")
{
    Telemetry telemetry(smallLimits); // a snapshot every 10 frames
    Topic& record = telemetry.topics().add({"lights.kept", SignalKind::Record, "test", TelemetryMode::Armed, false});
    telemetry.setMode(TelemetryMode::Armed);
    std::vector<RecordChange> firstOfFrame;
    for (uint64_t frame = 1; frame <= 21; ++frame) {
        telemetry.beginFrame(frame);
        LENS_RECORD(record, [] { return RecordFields{1, {}}; });
        telemetry.endFrame();
        const FrameStore::FrameView view = telemetry.store().frameAt(telemetry.store().frameCount() - 1);
        if (view.size() > 0) firstOfFrame.push_back(view[0].change);
    }
    // Frame 1 enters the subject; frames 10 and 20 are snapshots; nothing changed in between so nothing else is stored.
    CHECK(firstOfFrame == std::vector<RecordChange>{RecordChange::Entered, RecordChange::Snapshot, RecordChange::Snapshot});
}

TEST_CASE("a record topic that was Off and comes on enters its subjects again")
{
    Telemetry telemetry(smallLimits);
    Topic& record = telemetry.topics().add({"lights.kept", SignalKind::Record, "test", TelemetryMode::Armed, false});
    const auto frameWithSubject = [&](uint64_t frame) {
        telemetry.beginFrame(frame);
        LENS_RECORD(record, [] { return RecordFields{1, {}}; });
        telemetry.endFrame();
    };
    telemetry.setMode(TelemetryMode::Armed);
    frameWithSubject(1);
    CHECK(signalsOfLastFrame(telemetry) == 1);
    frameWithSubject(2);
    CHECK(signalsOfLastFrame(telemetry) == 0);
    telemetry.setMode(TelemetryMode::Off);
    frameWithSubject(3);
    telemetry.setMode(TelemetryMode::Armed);
    frameWithSubject(4);
    CHECK(signalsOfLastFrame(telemetry) == 1);
}

TEST_CASE("a whole frame of emitting on every kind of topic allocates nothing")
{
    Telemetry telemetry({1024 * sizeof(Signal), 16, 10});
    Topic& metric = telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false});
    Topic& span = telemetry.topics().add({"frame.update", SignalKind::Span, "test", TelemetryMode::Armed, false});
    Topic& record = telemetry.topics().add({"lights.kept", SignalKind::Record, "test", TelemetryMode::Armed, true});
    CopyingSink sink;
    sink.frames.reserve(1000);
    sink.sizes.reserve(1000);
    telemetry.addSink(sink);
    telemetry.setMode(TelemetryMode::Watch);
    runFrame(telemetry, 1);
    if (!allocationsAreCounted()) return;
    const AllocationTotals before = allocationTotals();
    for (uint64_t frame = 2; frame < 400; ++frame) {
        telemetry.beginFrame(frame);
        LENS_METRIC(metric, 1.0);
        {
            LENS_SPAN(span);
        }
        LENS_RECORD(record, [&] { return RecordFields{frame % 7, {}}; });
        telemetry.endFrame();
        if (frame == 100) telemetry.escalate(3);
        if (frame == 200) telemetry.setMode(TelemetryMode::Deep);
    }
    CHECK(allocationTotals().allocations == before.allocations);
}
