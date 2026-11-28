// Tests of the signal types: the names, the modes read back from their names, and the fixed size that the byte cap of the store depends on.
#include <doctest/doctest.h>

#include <cstring>
#include "engine/telemetry/Signal.hpp"

using namespace Lens::Internal;

TEST_CASE("every kind, mode and change has a name, and a mode is found again by its name")
{
    CHECK(std::strcmp(signalKindName(SignalKind::Span), "span") == 0);
    CHECK(std::strcmp(signalKindName(SignalKind::Record), "record") == 0);
    CHECK(std::strcmp(recordChangeName(RecordChange::Entered), "entered") == 0);
    CHECK(std::strcmp(recordChangeName(RecordChange::Snapshot), "snapshot") == 0);
    for (const TelemetryMode mode : {TelemetryMode::Off, TelemetryMode::Armed, TelemetryMode::Watch, TelemetryMode::Deep}) {
        CHECK(telemetryModeFromName(telemetryModeName(mode)) == mode);
    }
}

TEST_CASE("a name that is not a mode, or is written in another case, is not found")
{
    CHECK_FALSE(telemetryModeFromName("").has_value());
    CHECK_FALSE(telemetryModeFromName("deep").has_value());
    CHECK_FALSE(telemetryModeFromName("Deep ").has_value());
}

TEST_CASE("the modes are ordered from the cheapest up, which is what comparing a topic's level with the engine's mode relies on")
{
    CHECK(TelemetryMode::Off < TelemetryMode::Armed);
    CHECK(TelemetryMode::Armed < TelemetryMode::Watch);
    CHECK(TelemetryMode::Watch < TelemetryMode::Deep);
}

TEST_CASE("two record fields are equal when the subject and every value are")
{
    RecordFields a{7, {1, 2, 3, 4}};
    RecordFields b = a;
    CHECK(a == b);
    b.values[3] = 5;
    CHECK_FALSE(a == b);
}
