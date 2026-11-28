#pragma once

#include <filesystem>
#include <iosfwd>
#include <lens/app/Settings.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include "engine/profiling/RunRecorder.hpp"

namespace Lens::Internal {

    // What a saved run says about where it was made, so that two runs can be compared knowing what differed.
    struct ProfileRunInfo {
        std::string engineVersion;
        std::string backend;
        std::string gpu;
        EngineSettings settings; // in force when the run was saved
    };

    // The writers of a recording. They write to a stream, so they can be tested without files; saveProfile() puts them into a folder.

    // One row for each frame, with a header row. Times in milliseconds. The allocation columns are 0 in a build that does not count them.
    void writeFramesCsv(const RunRecorder& run, std::ostream& out);

    // Every scope of every frame, as Chrome trace events ("X": a name, a start and a length in microseconds): a track for the CPU, with a "Frame N" event
    // that holds the scopes of that frame, and a track for the GPU with the times it measured. The GPU's times are of a frame some frames behind and have no
    // start of their own, so they are laid one after the other from where the frame they were read in began: a picture of how long, not of when.
    void writeChromeTrace(const RunRecorder& run, std::ostream& out);

    // The run in a few numbers, see Profiler::save.
    [[nodiscard]] nlohmann::json makeSummary(const RunRecorder& run, const ProfileRunInfo& info);

    // Makes the folder if needed and writes frames.csv, trace.json and summary.json into it. Throws std::runtime_error, naming the file, when it cannot,
    // and when the recording holds no frame.
    void saveProfile(const RunRecorder& run, const ProfileRunInfo& info, const std::filesystem::path& directory);

} // Lens::Internal
