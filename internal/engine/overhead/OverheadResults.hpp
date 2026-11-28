#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Lens::Internal {

    // What the overhead harness measured, kept with the date and the machine it was measured on (a number without them says nothing: the machine's state moves timings, docs/profiling.md). The file is
    // the history that the gate compares with; results are only ever added.
    struct OverheadRecord {
        std::string scenario; // what was run ("telemetry-off")
        std::string mode;     // the variant against its baseline ("off", "armed", "watch", "restored")
        std::string date;     // "2026-11-28"
        std::string machine;  // the system and chip, as the harness reports them
        double meanMs{0.0};   // overhead per frame (variant minus baseline)
        double lowMs{0.0};    // its interval
        double highMs{0.0};
        double noiseMs{0.0};  // the A/A noise floor of the same session
        size_t pairs{0};
    };

    // The most results a file may hold, and the most it may weigh: it is read before it is trusted.
    inline constexpr size_t maxOverheadRecords = 10000;
    inline constexpr uintmax_t maxOverheadFileBytes = 4u << 20;

    // A file that is not there is an empty history. Throws std::runtime_error, naming the file, when it is too big, is not JSON, or a record is malformed.
    [[nodiscard]] std::vector<OverheadRecord> readOverheadResults(const std::filesystem::path& path);
    // Writes the whole history (the folder is made if needed). Throws std::runtime_error, naming the file, when it cannot be written, and std::invalid_argument for more than maxOverheadRecords.
    void writeOverheadResults(const std::filesystem::path& path, const std::vector<OverheadRecord>& records);

    // The latest earlier result for a scenario and mode, or null.
    [[nodiscard]] const OverheadRecord* latestResult(const std::vector<OverheadRecord>& history, const std::string& scenario, const std::string& mode);

    // A change smaller than this per frame is not something the method can tell from one session to the next (the noise floor of a single session is itself noisy at the scale of nanoseconds), so the gate never fails on it.
    inline constexpr double minimumRegressionMs = 0.001;

    struct GateResult {
        bool regressed{false};
        bool hadHistory{false};
        std::string text; // one line: what was compared and what was found
    };
    // Compares a new result with the latest one of the history (the noise floor is the largest of the two sessions' and minimumRegressionMs).
    [[nodiscard]] GateResult gateAgainstHistory(const OverheadRecord& current, const std::vector<OverheadRecord>& history);

} // Lens::Internal
