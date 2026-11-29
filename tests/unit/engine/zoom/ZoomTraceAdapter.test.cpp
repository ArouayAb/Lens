// Tests of ZoomTraceAdapter: what the trace methods read from the telemetry core: the topics, turning them on, and the records of the frames the store remembers, with every filter, the limit, and the shape of each kind.
#include <doctest/doctest.h>

#if LENS_INSPECT

#include <algorithm>
#include <set>
#include "engine/zoom/ZoomTraceAdapter.hpp"
#include "zoom/server/trace/TraceMethods.hpp"

using namespace Lens::Internal;
using Json = nlohmann::json;

namespace {

    struct Fixture {
        Telemetry core{TelemetryLimits{512 * sizeof(Signal), 20, 10}};
        ZoomTraceAdapter adapter{core};
        Topic& kept = core.topics().add({"lights.kept", SignalKind::Record, "lighting", TelemetryMode::Watch, false, std::nullopt, "", "Lights kept"});
        Topic& cost = core.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Armed, false, std::nullopt, "ms"});
        Topic& step = core.topics().add({"physics.step", SignalKind::Span, "test", TelemetryMode::Armed, false});

        // Frame `number`: lights `from` to `to - 1` are kept; the cost is the frame number.
        void frame(uint64_t number, uint64_t from, uint64_t to)
        {
            core.beginFrame(number);
            for (uint64_t light = from; light < to; ++light) LENS_RECORD(kept, [&] { return RecordFields{light, {static_cast<float>(light - from), 0, 0, 0}}; });
            LENS_METRIC(cost, static_cast<double>(number));
            {
                LENS_SPAN(step);
            }
            core.endFrame();
        }
    };

} // namespace

TEST_CASE("the topics are listed with their kind, owner, label, unit, level and what they do now")
{
    Fixture f;
    const auto topics = f.adapter.topics();
    REQUIRE(topics.size() == 3);
    CHECK(topics[0].name == "lights.kept");
    CHECK(topics[0].kind == "record");
    CHECK(topics[0].owner == "lighting");
    CHECK(topics[0].label == "Lights kept");
    CHECK(topics[0].level == "Watch");
    CHECK(topics[0].mode == "Off");
    CHECK(topics[1].unit == "ms");
    CHECK(topics[2].kind == "span");
}

TEST_CASE("the topics say the work they have cost: the signals written for each and their bytes")
{
    Fixture f;
    f.adapter.enable({"lights.kept", "frame.cost"}, "");
    f.frame(1, 0, 3);
    f.frame(2, 0, 3);
    f.frame(3, 1, 4);
    const auto topics = f.adapter.topics();
    CHECK(topics[1].signals == 3); // frame.cost: one a frame
    CHECK(topics[1].bytes == 3 * sizeof(Signal));
    CHECK(topics[0].signals > 3);  // lights.kept: the entries of the first frame and the changes after
    CHECK(topics[0].bytes == topics[0].signals * sizeof(Signal));
    CHECK(topics[2].signals == 0); // physics.step was not enabled: no work
}

TEST_CASE("enabling turns a topic on at the next frame, in its level when no mode is given, and the name that is not a topic is returned")
{
    Fixture f;
    const auto unknown = f.adapter.enable({"lights.kept", "nope.nothing"}, "");
    CHECK(unknown == std::vector<std::string>{"nope.nothing"});
    CHECK_FALSE(f.kept.on()); // not in the middle of a frame: at the next boundary
    f.frame(1, 0, 3);
    CHECK(f.kept.mode() == TelemetryMode::Watch);
    CHECK(f.adapter.topics()[0].mode == "Watch");
}

TEST_CASE("a mode can be chosen, a topic turned off, and the engine's own choice given back")
{
    Fixture f;
    f.adapter.enable({"lights.kept"}, "Deep");
    f.frame(1, 0, 1);
    CHECK(f.kept.deep());
    f.adapter.enable({"lights.kept"}, "Off");
    f.frame(2, 0, 1);
    CHECK_FALSE(f.kept.on());
    f.adapter.enable({"lights.kept"}, "Auto");
    f.core.setMode(TelemetryMode::Watch);
    f.frame(3, 0, 1);
    CHECK(f.kept.mode() == TelemetryMode::Watch); // the engine's mode decides again
    f.adapter.enable({"lights.kept"}, "Nonsense"); // not a mode: the level
    f.frame(4, 0, 1);
    CHECK(f.kept.mode() == TelemetryMode::Watch);
}

TEST_CASE("an engine that remembers no frame answers with no range and no records")
{
    Fixture f;
    const Zoom::TraceAnswer answer = f.adapter.query({});
    CHECK_FALSE(answer.firstFrame.has_value());
    CHECK_FALSE(answer.lastFrame.has_value());
    CHECK(answer.records.empty());
    CHECK_FALSE(answer.truncated);
}

TEST_CASE("a past frame range can be read with no earlier subscription: the records of a topic that was on then")
{
    Fixture f;
    f.adapter.enable({"lights.kept", "frame.cost"}, "");
    for (uint64_t frame = 1; frame <= 12; ++frame) f.frame(frame, 0, 5 + (frame % 2)); // light 5 comes and goes
    Zoom::TraceQuery query;
    query.topics = {"lights.kept"};
    query.from = 4;
    query.to = 6;
    const Zoom::TraceAnswer answer = f.adapter.query(query);
    CHECK(*answer.firstFrame == 1);
    CHECK(*answer.lastFrame == 12);
    REQUIRE_FALSE(answer.records.empty());
    for (const Json& record : answer.records) {
        const uint64_t frame = std::stoull(record["frame"].get<std::string>());
        CHECK(frame >= 4);
        CHECK(frame <= 6);
        CHECK(record["topic"] == "lights.kept");
    }
}

TEST_CASE("the records of a topic say what changed and about what: the subject and the change, and nothing else of the frame")
{
    Fixture f;
    f.adapter.enable({"lights.kept"}, "");
    f.frame(1, 0, 3);  // 0, 1, 2 enter
    f.frame(2, 1, 4);  // 0 leaves, 3 enters; 1 and 2 change their number
    Zoom::TraceQuery query;
    query.topics = {"lights.kept"};
    query.from = 2;
    query.to = 2;
    const Zoom::TraceAnswer answer = f.adapter.query(query);
    std::set<std::string> entered, left;
    for (const Json& record : answer.records) {
        const std::string change = record["data"]["change"];
        const std::string subject = std::to_string(record["data"]["subject"].get<uint64_t>());
        if (change == "entered") entered.insert(subject);
        if (change == "left") left.insert(subject);
    }
    CHECK(entered == std::set<std::string>{"3"});
    CHECK(left == std::set<std::string>{"0"});
}

TEST_CASE("the filters: by the thing a record is about, by the change, and the kinds that are not records pass only when no filter speaks of records")
{
    Fixture f;
    f.adapter.enable({"lights.kept", "frame.cost", "physics.step"}, "");
    f.frame(1, 0, 4);
    f.frame(2, 2, 6);

    Zoom::TraceQuery bySubject;
    bySubject.subject = 3;
    for (const Json& record : f.adapter.query(bySubject).records) {
        CHECK(record["topic"] == "lights.kept"); // a metric and a span have no subject
        CHECK(record["data"]["subject"] == 3);
    }
    Zoom::TraceQuery byChange;
    byChange.changes = {"left"};
    const Zoom::TraceAnswer left = f.adapter.query(byChange);
    REQUIRE(left.records.size() == 2); // lights 0 and 1 left in frame 2
    for (const Json& record : left.records) CHECK(record["data"]["change"] == "left");

    Zoom::TraceQuery none;
    none.topics = {"frame.cost", "physics.step"};
    CHECK(f.adapter.query(none).records.size() == 4); // without a filter, a metric and a span from each of two frames
}

TEST_CASE("a metric and a span are told by their values, in the order of the frames")
{
    Fixture f;
    f.adapter.enable({"frame.cost", "physics.step"}, "");
    f.frame(1, 0, 0);
    f.frame(2, 0, 0);
    Zoom::TraceQuery query;
    query.topics = {"frame.cost"};
    const Zoom::TraceAnswer metrics = f.adapter.query(query);
    REQUIRE(metrics.records.size() == 2);
    CHECK(metrics.records[0]["frame"] == "1");
    CHECK(metrics.records[0]["data"]["value"] == 1.0);
    CHECK(metrics.records[1]["data"]["value"] == 2.0);
    query.topics = {"physics.step"};
    const Zoom::TraceAnswer spans = f.adapter.query(query);
    REQUIRE(spans.records.size() == 2);
    CHECK(spans.records[0]["data"].contains("durationMs"));
    CHECK(spans.records[0]["data"]["depth"] == 0);
}

TEST_CASE("the limit cuts the answer and says it did, and a query for names that are not topics, or for frames that are not there, finds nothing")
{
    Fixture f;
    f.adapter.enable({"lights.kept"}, "");
    f.frame(1, 0, 10);
    Zoom::TraceQuery limited;
    limited.limit = 4;
    const Zoom::TraceAnswer cut = f.adapter.query(limited);
    CHECK(cut.records.size() == 4);
    CHECK(cut.truncated);
    Zoom::TraceQuery wrong;
    wrong.topics = {"nope.nothing"};
    CHECK(f.adapter.query(wrong).records.empty());
    Zoom::TraceQuery late;
    late.from = 500;
    CHECK(f.adapter.query(late).records.empty());
    Zoom::TraceQuery backwards;
    backwards.from = 5;
    backwards.to = 2;
    CHECK(f.adapter.query(backwards).records.empty());
}

TEST_CASE("over a long run the store holds to its byte cap: the oldest frames are the ones gone, and the range says so")
{
    Fixture f;
    f.adapter.enable({"lights.kept", "frame.cost"}, "");
    const size_t cap = f.core.store().byteCapacity();
    for (uint64_t frame = 1; frame <= 5000; ++frame) f.frame(frame, 0, 20 + frame % 3);
    CHECK(f.core.store().byteCapacity() == cap);
    const Zoom::TraceAnswer answer = f.adapter.query({{}, std::nullopt, std::nullopt, std::nullopt, {}, 1});
    CHECK(*answer.lastFrame == 5000);
    CHECK(*answer.firstFrame > 4900); // 20 frames at most are kept
    Zoom::TraceQuery old;
    old.to = 100; // gone long ago
    CHECK(f.adapter.query(old).records.empty());
}

TEST_CASE("the names of the changes of a record are the ones the protocol accepts in a filter")
{
    Fixture f;
    Zoom::MethodTable table;
    Zoom::TraceSubscriptions subscriptions;
    Zoom::TracePins pins;
    Zoom::registerTraceMethods(table, f.adapter, subscriptions, pins);
    const Json allowed = table.find("trace.query")->info.paramsSchema["properties"]["filter"]["properties"]["changes"]["items"]["enum"];
    for (const RecordChange change : {RecordChange::Entered, RecordChange::Left, RecordChange::Changed, RecordChange::Snapshot}) {
        CHECK(std::find(allowed.begin(), allowed.end(), Json(recordChangeName(change))) != allowed.end());
    }
    CHECK(allowed.size() == 4);
}

TEST_CASE("topics a client turned on are released to the engine's own mode, but a pin the engine had set itself stays")
{
    Fixture f;
    f.core.setMode(TelemetryMode::Armed);
    f.core.pinTopic("physics.step", TelemetryMode::Deep); // the engine's own pin (what a setting does)
    f.adapter.enable({"lights.kept", "physics.step"}, "Watch");
    f.core.beginFrame(1);
    f.core.endFrame();
    CHECK(f.kept.mode() == TelemetryMode::Watch);
    CHECK(f.step.mode() == TelemetryMode::Watch);
    CHECK(f.adapter.topics()[0].pinned);

    f.adapter.release({"lights.kept", "physics.step", "frame.cost"}); // a name the client did not turn on is left alone
    f.core.beginFrame(2);
    f.core.endFrame();
    CHECK(f.kept.mode() == TelemetryMode::Off); // Armed engine, level Watch: the engine's own choice
    CHECK_FALSE(f.adapter.topics()[0].pinned);
    CHECK(f.step.mode() == TelemetryMode::Deep); // the engine's pin is back
    CHECK(f.adapter.topics()[2].pinned);
    CHECK(f.cost.mode() == TelemetryMode::Armed);
}

TEST_CASE("a topic that was released is not released again, and Auto from the client gives the engine's pin back too")
{
    Fixture f;
    f.core.pinTopic("physics.step", TelemetryMode::Armed);
    f.adapter.enable({"physics.step"}, "Deep");
    f.adapter.enable({"physics.step"}, "Auto");
    f.core.beginFrame(1);
    f.core.endFrame();
    CHECK(f.step.pin() == TelemetryMode::Armed);
    f.core.pinTopic("physics.step", TelemetryMode::Watch); // something else pinned it since
    f.adapter.release({"physics.step"});                  // not the client's any more: untouched
    CHECK(f.step.pin() == TelemetryMode::Watch);
}

#endif // LENS_INSPECT
