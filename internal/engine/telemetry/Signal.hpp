#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

namespace Lens::Internal {

    // The three kinds of signal of the telemetry core (docs/telemetry.md): a timed scope, a number per frame, and a structured decision.
    enum class SignalKind : uint8_t { Span, Metric, Record };

    // How much a topic does, from the cheapest up. A topic that is Off costs one branch. The other three are the modes of the inspection protocol (Zoom::InspectMode); the engine adapts between them,
    // because the engine does not depend on the server.
    enum class TelemetryMode : uint8_t { Off, Armed, Watch, Deep };

    // What a record says about its subject, compared with the frame before: it came (Entered), it went (Left), its values changed (Changed), or it is listed in a full snapshot (Snapshot).
    enum class RecordChange : uint8_t { Entered, Left, Changed, Snapshot };

    [[nodiscard]] const char* signalKindName(SignalKind kind) noexcept;
    [[nodiscard]] const char* telemetryModeName(TelemetryMode mode) noexcept;
    [[nodiscard]] const char* recordChangeName(RecordChange change) noexcept;
    [[nodiscard]] std::optional<TelemetryMode> telemetryModeFromName(std::string_view name) noexcept;

    // What a record holds: the thing it is about (an entity id, a light index) and a few numbers (a distance, a level of detail). Fixed in size, so a record is copied, never allocated.
    inline constexpr size_t recordValueCount = 4;
    struct RecordFields {
        uint64_t subject{0};
        std::array<float, recordValueCount> values{};

        [[nodiscard]] bool operator==(const RecordFields&) const = default;
    };

    // One signal as the store keeps it: the same fixed size for every kind, no pointer, no string (the topic is a number; its name is in the registry).
    //   Span:   `first` is the start in milliseconds from the start of the frame, `second` the duration (a scope still open when the frame ends is closed there), `depth` how many scopes were open around it, and `record.subject` a number the code that ended it chose (the profiler puts the allocations made inside it).
    //   Metric: `first` is the value.
    //   Record: `change` and `record`.
    struct Signal {
        uint32_t topic{0};
        SignalKind kind{SignalKind::Metric};
        RecordChange change{RecordChange::Snapshot};
        uint16_t depth{0};
        double first{0.0};
        double second{0.0};
        RecordFields record{};
    };
    static_assert(std::is_trivially_copyable_v<Signal>, "a signal is copied into the store");
    static_assert(sizeof(Signal) == 48, "the size of a signal sets how many fit in the byte cap: change it on purpose");

} // Lens::Internal
