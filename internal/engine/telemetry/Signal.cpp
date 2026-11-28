#include "engine/telemetry/Signal.hpp"

#include <array>

namespace Lens::Internal {

    namespace {

        constexpr std::array<const char*, 3> kindNames{"span", "metric", "record"};
        constexpr std::array<const char*, 4> modeNames{"Off", "Armed", "Watch", "Deep"};
        constexpr std::array<const char*, 4> changeNames{"entered", "left", "changed", "snapshot"};

    } // namespace

    const char* signalKindName(SignalKind kind) noexcept
    {
        return kindNames[static_cast<size_t>(kind)];
    }

    const char* telemetryModeName(TelemetryMode mode) noexcept
    {
        return modeNames[static_cast<size_t>(mode)];
    }

    const char* recordChangeName(RecordChange change) noexcept
    {
        return changeNames[static_cast<size_t>(change)];
    }

    std::optional<TelemetryMode> telemetryModeFromName(std::string_view name) noexcept
    {
        for (size_t i = 0; i < modeNames.size(); ++i) {
            if (name == modeNames[i]) return static_cast<TelemetryMode>(i);
        }
        return std::nullopt;
    }

} // Lens::Internal
