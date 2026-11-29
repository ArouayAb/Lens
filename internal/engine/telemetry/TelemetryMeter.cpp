#include "engine/telemetry/TelemetryMeter.hpp"

namespace Lens::Internal {

    namespace {

        constexpr const char* meterOwner = "telemetry";
        constexpr const char* unitPercent = "%";
        constexpr double percent = 100.0;

        Topic* make(Telemetry& core, const char* name, const char* unit, const char* label)
        {
            return &core.topics().add({name, SignalKind::Metric, meterOwner, TelemetryMode::Armed, false, TelemetryMode::Armed, unit, label});
        }

    } // namespace

    TelemetryMeter::TelemetryMeter(Telemetry& core) : core_(core)
    {
        signals_ = make(core, "telemetry.signals", "", "Signals written");
        bytes_ = make(core, "telemetry.bytes", unitBytes, "Bytes written");
        ringUsed_ = make(core, "telemetry.ringUsed", unitPercent, "Store ring in use");
    }

    void TelemetryMeter::emit()
    {
        const FrameStore& store = core_.store();
        const double written = static_cast<double>(store.signalsThisFrame());
        LENS_METRIC(*signals_, written);
        LENS_METRIC(*bytes_, written * static_cast<double>(sizeof(Signal)));
        LENS_METRIC(*ringUsed_, store.ringUsed() * percent);
    }

} // Lens::Internal
