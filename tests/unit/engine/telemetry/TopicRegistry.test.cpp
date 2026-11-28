// Tests of TopicRegistry: adding topics (and every way that is refused), finding them, and how the engine's mode, a pin and an escalation decide each topic's mode.
#include <doctest/doctest.h>

#include <string>
#include "engine/telemetry/TopicRegistry.hpp"

using namespace Lens::Internal;

namespace {

    struct Fixture {
        FrameStore store{64 * sizeof(Signal), 8};
        TopicRegistry registry{store};
    };

    TopicSpec spec(const char* name, TelemetryMode level = TelemetryMode::Watch, bool escalates = false)
    {
        return {name, SignalKind::Metric, "test", level, escalates};
    }

} // namespace

TEST_CASE("topics are found by name, in the order they were added, and an unknown name finds nothing")
{
    Fixture f;
    Topic& a = f.registry.add(spec("a.one"));
    Topic& b = f.registry.add(spec("b.two"));
    CHECK(f.registry.size() == 2);
    CHECK(f.registry.find("a.one") == &a);
    CHECK(f.registry.find("b.two") == &b);
    CHECK(f.registry.find("c.three") == nullptr);
    CHECK(f.registry.find("") == nullptr);
    CHECK(&f.registry.at(1) == &b);
    CHECK(a.id() == 0);
    CHECK(b.id() == 1);
}

TEST_CASE("a name that is taken is refused, and the topic that was there is left alone")
{
    Fixture f;
    Topic& first = f.registry.add(spec("a.one"));
    CHECK_THROWS_WITH_AS(f.registry.add(spec("a.one")), doctest::Contains("already registered"), std::invalid_argument);
    CHECK(f.registry.size() == 1);
    CHECK(f.registry.find("a.one") == &first);
}

TEST_CASE("a topic with a bad name, no owner or the level Off is refused with the reason")
{
    Fixture f;
    CHECK_THROWS_WITH_AS(f.registry.add(spec("")), doctest::Contains("needs a name"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec(std::string(TopicRegistry::maxNameLength + 1, 'a').c_str())), doctest::Contains("longer than"), std::invalid_argument);
    CHECK_NOTHROW(f.registry.add(spec(std::string(TopicRegistry::maxNameLength, 'a').c_str())));
    CHECK_NOTHROW(f.registry.add(spec("Canvas screen"))); // a profiler scope has a space and capitals
    CHECK_NOTHROW(f.registry.add(spec("Climber: find a handhold")));
    CHECK_THROWS_WITH_AS(f.registry.add(spec(" leading")), doctest::Contains("space"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec("trailing ")), doctest::Contains("space"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec("tab\tinside")), doctest::Contains("printable"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec("caf\xC3\xA9")), doctest::Contains("printable"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec("new\nline")), doctest::Contains("printable"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add({"x", SignalKind::Metric, "", TelemetryMode::Watch, false}), doctest::Contains("owner"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add(spec("x", TelemetryMode::Off)), doctest::Contains("Off"), std::invalid_argument);
    CHECK(f.registry.size() == 3); // the long name and the two scope names are the ones that were accepted
}

TEST_CASE("the registry holds maxTopics and refuses the next one, and the topics already made stay where they are")
{
    Fixture f;
    const Topic* first = &f.registry.add(spec("t.0"));
    for (size_t i = 1; i < TopicRegistry::maxTopics; ++i) f.registry.add(spec(("t." + std::to_string(i)).c_str()));
    CHECK_THROWS_WITH_AS(f.registry.add(spec("one.more")), doctest::Contains("already"), std::invalid_argument);
    CHECK(f.registry.find("t.0") == first);
    CHECK(f.registry.size() == TopicRegistry::maxTopics);
}

TEST_CASE("a topic runs at the engine's mode when its level is reached, and is Off when it is not")
{
    Fixture f;
    Topic& armed = f.registry.add(spec("level.armed", TelemetryMode::Armed));
    Topic& watch = f.registry.add(spec("level.watch", TelemetryMode::Watch));
    Topic& deep = f.registry.add(spec("level.deep", TelemetryMode::Deep));
    f.registry.applyModes(TelemetryMode::Off, false);
    CHECK_FALSE(armed.on());
    f.registry.applyModes(TelemetryMode::Armed, false);
    CHECK(armed.mode() == TelemetryMode::Armed);
    CHECK_FALSE(watch.on());
    f.registry.applyModes(TelemetryMode::Watch, false);
    CHECK(armed.mode() == TelemetryMode::Watch);
    CHECK(watch.mode() == TelemetryMode::Watch);
    CHECK_FALSE(deep.on());
    f.registry.applyModes(TelemetryMode::Deep, false);
    CHECK(deep.deep());
    f.registry.applyModes(TelemetryMode::Armed, false);
    CHECK_FALSE(deep.on());
}

TEST_CASE("a pinned topic keeps its mode whatever the engine does, until it is let go")
{
    Fixture f;
    Topic& topic = f.registry.add(spec("a.one", TelemetryMode::Deep));
    CHECK(f.registry.pin("a.one", TelemetryMode::Armed));
    f.registry.applyModes(TelemetryMode::Watch, false);
    CHECK(topic.mode() == TelemetryMode::Armed);
    f.registry.applyModes(TelemetryMode::Off, false);
    CHECK(topic.mode() == TelemetryMode::Armed);
    CHECK(f.registry.pin("a.one", TelemetryMode::Off));
    f.registry.applyModes(TelemetryMode::Deep, false);
    CHECK_FALSE(topic.on());
    CHECK(f.registry.unpin("a.one"));
    f.registry.applyModes(TelemetryMode::Deep, false);
    CHECK(topic.deep());
}

TEST_CASE("a topic made pinned has its mode from the start, and the engine's mode does not move it")
{
    Fixture f;
    Topic& on = f.registry.add({"p.on", SignalKind::Span, "test", TelemetryMode::Watch, false, TelemetryMode::Armed});
    Topic& off = f.registry.add({"p.off", SignalKind::Span, "test", TelemetryMode::Armed, false, TelemetryMode::Off});
    CHECK(on.mode() == TelemetryMode::Armed);
    CHECK_FALSE(off.on());
    f.registry.applyModes(TelemetryMode::Deep, false);
    CHECK(on.mode() == TelemetryMode::Armed);
    CHECK_FALSE(off.on());
}

TEST_CASE("pinning or letting go of a topic that does not exist says so")
{
    Fixture f;
    CHECK_FALSE(f.registry.pin("nope", TelemetryMode::Deep));
    CHECK_FALSE(f.registry.unpin("nope"));
}

TEST_CASE("an escalation puts the topics that escalate at Deep, and only those, unless the engine is Off or the topic is pinned")
{
    Fixture f;
    Topic& escalating = f.registry.add(spec("e.deep", TelemetryMode::Deep, true));
    Topic& plain = f.registry.add(spec("p.deep", TelemetryMode::Deep, false));
    Topic& cheap = f.registry.add(spec("c.watch", TelemetryMode::Watch, false));
    Topic& pinned = f.registry.add(spec("n.deep", TelemetryMode::Deep, true));
    f.registry.pin("n.deep", TelemetryMode::Off);
    f.registry.applyModes(TelemetryMode::Watch, true);
    CHECK(escalating.deep());
    CHECK_FALSE(plain.on());
    CHECK(cheap.mode() == TelemetryMode::Watch);
    CHECK_FALSE(pinned.on());
    f.registry.applyModes(TelemetryMode::Off, true);
    CHECK_FALSE(escalating.on());
    f.registry.applyModes(TelemetryMode::Watch, false);
    CHECK_FALSE(escalating.on());
}

TEST_CASE("a topic has a unit and a label, the label is the name when none is given, and both are limited")
{
    Fixture f;
    Topic& plain = f.registry.add({"p.plain", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "", ""});
    CHECK(plain.unit().empty());
    CHECK(plain.label() == "p.plain");
    Topic& fancy = f.registry.add({"p.fancy", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "ms", "Frame time"});
    CHECK(fancy.unit() == "ms");
    CHECK(fancy.label() == "Frame time");
    CHECK_THROWS_WITH_AS(f.registry.add({"p.long.unit", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "123456789", ""}), doctest::Contains("unit"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add({"p.bad.unit", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "\xC2\xB5s", ""}), doctest::Contains("unit"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add({"p.long.label", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "", std::string(TopicRegistry::maxLabelLength + 1, 'x')}), doctest::Contains("label"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(f.registry.add({"p.bad.label", SignalKind::Metric, "test", TelemetryMode::Watch, false, std::nullopt, "", "new\nline"}), doctest::Contains("label"), std::invalid_argument);
}
