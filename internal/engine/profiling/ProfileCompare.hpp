#pragma once

#include <filesystem>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <vector>

namespace Lens::Internal {

    // Compares two saved runs (the summary.json of Profiler::save) and says what got better and what got worse. It is what `lens_profile_compare` prints and
    // what decides its exit code. Every number compared is one where less is better (times, counts of work, memory), so a rise is a regression.

    struct CompareOptions {
        // A gated number that rose by more than this share (in percent) makes the comparison fail. Two runs of the same program on the same machine differ: the
        // average frame time of 1500 frames varied by about 2% (see docs/profiling.md), so 10% is a change that can be told from noise.
        double maxRegressPercent{10.0};
        // A time that moved by less than this many milliseconds is noise whatever its share is: 0.02 ms to 0.04 ms is +100% and means nothing.
        double minChangeMs{0.05};
        // The numbers that can make the comparison fail, by their name in the table ("frameMs.average"). The others are shown but never fail it.
        // The average and the median, because they are the two that repeat: on the machine the baselines come from, identical runs differ by 3% and 1% in them,
        // and by 40% in the 1% low (a few slow frames more or fewer put it in or out of the spikes). Name the 1% low with --gate to gate on it.
        std::vector<std::string> gate{"frameMs.average", "frameMs.median"};
        // How many scopes to list, the ones that cost most in either run.
        size_t scopes{8};
        // Treat runs made on another GPU, backend or with other settings, or on a machine that behaved differently (see Comparison::machineDiffers), as an error and not as a note.
        bool strictSetup{false};
    };

    struct CompareRow {
        std::string metric;   // "frameMs.average", "scope: Update"
        std::string unit;     // "ms", "bytes" or "" for a count
        double baseline{0.0};
        double current{0.0};
        double changePercent{0.0}; // (current - baseline) / baseline, in percent; 0 when both are 0, and not meaningful when the baseline is 0
        bool gated{false};
        bool regressed{false};     // gated, and rose by more than the limit (and, for a time, by more than minChangeMs)
    };

    struct Comparison {
        std::vector<CompareRow> rows;
        std::vector<std::string> notes; // what differs between the two runs besides the numbers: the GPU, the version, the settings
        bool regressed{false};          // any row regressed
        bool setupDiffers{false};       // the backend, the GPU or the settings are not the same
        bool machineDiffers{false};     // the GPU did the same work in both runs but took much longer in one: the machine was in another state, and the times are not comparable
    };

    // Reads a summary: `path` is the file, or a folder that holds summary.json. Throws std::runtime_error, naming the file, when it cannot be read or is not
    // JSON, and when it does not look like a summary (no "frameMs").
    [[nodiscard]] nlohmann::json readSummary(const std::filesystem::path& path);

    // Throws std::invalid_argument when a gated name is not in the table.
    [[nodiscard]] Comparison compareSummaries(const nlohmann::json& baseline, const nlohmann::json& current, const CompareOptions& options);

    // The table as text, one row for each number, then the notes and a last line that says whether the run passed.
    [[nodiscard]] std::string formatComparison(const Comparison& comparison, const CompareOptions& options);

    // The command line of lens_profile_compare: `BASELINE CURRENT [--max-regress PERCENT] [--min-change-ms MS] [--gate NAME,NAME] [--scopes N] [--strict-setup]`.
    struct CompareArguments {
        std::filesystem::path baseline;
        std::filesystem::path current;
        CompareOptions options;
        bool help{false};
    };
    // Throws std::invalid_argument, naming the option, for a missing or wrong value, an unknown option, or the wrong number of files.
    [[nodiscard]] CompareArguments parseCompareArguments(const std::vector<std::string>& arguments);
    [[nodiscard]] std::string compareUsage();

} // Lens::Internal
