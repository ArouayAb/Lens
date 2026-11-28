#include "engine/profiling/ProfileExport.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <map>
#include <nlohmann/json.hpp>
#include <ostream>
#include <stdexcept>
#include "engine/settings/SettingsImpl.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        constexpr double microsecondsPerMillisecond = 1000.0;
        constexpr int traceProcess = 1;
        constexpr int cpuTrack = 1;
        constexpr int gpuTrack = 2;
        // The slowest 1% and 0.1% of the frames: the frame time that is not reached by the other 99% (99.9%) of them, found by rank like Stats does.
        constexpr double onePercent = 0.99;
        constexpr double pointOnePercent = 0.999;

        // A file's stream with numbers written the same way on every machine (a decimal point, whatever the locale).
        void prepare(std::ostream& out)
        {
            out.imbue(std::locale::classic());
            out.setf(std::ios::fixed);
        }

        // A string as JSON text: in quotes, with what must be escaped. Names are the game's, so anything can come.
        std::string quoted(const char* text)
        {
            std::string result = "\"";
            for (const char* c = text; *c != '\0'; ++c) {
                const auto byte = static_cast<unsigned char>(*c);
                switch (*c) {
                    case '"': result += "\\\""; break;
                    case '\\': result += "\\\\"; break;
                    case '\n': result += "\\n"; break;
                    case '\t': result += "\\t"; break;
                    case '\r': result += "\\r"; break;
                    default:
                        if (byte < 0x20) {
                            static constexpr char digits[] = "0123456789abcdef";
                            result += "\\u00";
                            result += digits[byte >> 4];
                            result += digits[byte & 0xF];
                        } else {
                            result += *c;
                        }
                }
            }
            return result + '"';
        }

        // The frame time that this share of the frames does not exceed, by rank rounded up (the same rule as Engine::stats()).
        double percentile(const std::vector<double>& sortedAscending, double share)
        {
            const size_t count = sortedAscending.size();
            const auto rank = static_cast<size_t>(std::ceil(share * static_cast<double>(count)));
            return sortedAscending[std::min(std::max<size_t>(rank, 1), count) - 1];
        }

        double average(double total, size_t count)
        {
            return count > 0 ? total / static_cast<double>(count) : 0.0;
        }

        double fpsOf(double milliseconds)
        {
            return milliseconds > 0.0 ? 1000.0 / milliseconds : 0.0;
        }

        struct ScopeTotals {
            uint64_t count{0};
            double totalMs{0.0};
            double maxMs{0.0};
            uint64_t allocations{0};
        };

        // The numbers of a series, as they appear in the summary.
        Json describe(const std::vector<double>& values)
        {
            std::vector<double> sorted = values;
            std::sort(sorted.begin(), sorted.end());
            double total = 0.0;
            for (const double value : sorted) total += value;
            Json result;
            result["average"] = average(total, sorted.size());
            result["median"] = percentile(sorted, 0.5);
            result["minimum"] = sorted.front();
            result["maximum"] = sorted.back();
            result["onePercentLow"] = percentile(sorted, onePercent);
            result["pointOnePercentLow"] = percentile(sorted, pointOnePercent);
            return result;
        }

    } // namespace

    void writeFramesCsv(const RunRecorder& run, std::ostream& out)
    {
        prepare(out);
        out.precision(4);
        out << "frame,startMs,frameMs,eventsMs,entitiesMs,acquireMs,recordMs,presentMs,gpuMs,drawCalls,triangles,physicsBodies,physicsAwakeBodies,physicsSteps,physicsStepMs,allocations,allocatedBytes,scopes,hitch\n";
        for (size_t i = 0; i < run.frameCount(); ++i) {
            const RunRecorder::Frame& frame = run.frame(i);
            const FrameSample& s = frame.sample;
            out << s.frame << ',' << frame.startMs << ',' << s.frameMs << ',' << s.stages.events << ',' << s.stages.entities << ',' << s.stages.acquire << ','
                << s.stages.record << ',' << s.stages.present << ',' << s.gpuMs << ',' << s.drawCalls << ',' << s.triangles << ',' << s.physics.bodies << ','
                << s.physics.awakeBodies << ',' << s.physics.steps << ',' << s.physics.stepMs << ',' << s.allocations << ',' << s.allocatedBytes << ',' << s.scopeCount << ',' << (s.hitch ? 1 : 0) << '\n';
        }
    }

    void writeChromeTrace(const RunRecorder& run, std::ostream& out)
    {
        prepare(out);
        out.precision(3); // microseconds to the nanosecond
        out << "{\"displayTimeUnit\":\"ms\",\"traceEvents\":[\n";
        out << "{\"ph\":\"M\",\"pid\":" << traceProcess << ",\"name\":\"process_name\",\"args\":{\"name\":\"Lens\"}},\n";
        out << "{\"ph\":\"M\",\"pid\":" << traceProcess << ",\"tid\":" << cpuTrack << ",\"name\":\"thread_name\",\"args\":{\"name\":\"CPU: the engine's thread\"}},\n";
        out << "{\"ph\":\"M\",\"pid\":" << traceProcess << ",\"tid\":" << gpuTrack << ",\"name\":\"thread_name\",\"args\":{\"name\":\"GPU (frames a little behind)\"}}";

        const auto event = [&](int track, const std::string& name, double startMs, double durationMs) {
            out << ",\n{\"ph\":\"X\",\"pid\":" << traceProcess << ",\"tid\":" << track << ",\"name\":" << name << ",\"ts\":" << startMs * microsecondsPerMillisecond
                << ",\"dur\":" << durationMs * microsecondsPerMillisecond;
        };

        for (size_t i = 0; i < run.frameCount(); ++i) {
            const RunRecorder::Frame& frame = run.frame(i);
            event(cpuTrack, "\"Frame " + std::to_string(frame.sample.frame) + "\"", frame.startMs, frame.sample.frameMs);
            out << ",\"args\":{\"frame\":" << frame.sample.frame << ",\"hitch\":" << (frame.sample.hitch ? "true" : "false") << "}}";
            for (const ProfileScopeRecord& scope : run.scopesOf(frame)) {
                event(cpuTrack, quoted(scope.name), frame.startMs + scope.startMs, scope.durationMs);
                if (scope.allocations > 0) out << ",\"args\":{\"allocations\":" << scope.allocations << '}';
                out << "}";
            }
            double gpuStart = frame.startMs;
            for (const GpuPassTime& pass : run.gpuPassesOf(frame)) {
                event(gpuTrack, quoted(pass.name), gpuStart, pass.milliseconds);
                out << "}";
                // The first pass is "Frame", all of it, and the others are parts of it: only the parts follow one another.
                if (&pass != run.gpuPassesOf(frame).data()) gpuStart += pass.milliseconds;
            }
        }
        out << "\n]}\n";
    }

    Json makeSummary(const RunRecorder& run, const ProfileRunInfo& info)
    {
        if (run.frameCount() == 0) throw std::runtime_error("nothing was recorded: no frame was kept (the profiler must be on, and the warm-up frames are not kept)");

        std::vector<double> frameTimes;
        double stageTotals[5] = {};
        double gpuTotal = 0.0, drawCallsTotal = 0.0, trianglesTotal = 0.0, physicsStepTotal = 0.0, physicsStepMax = 0.0;
        uint32_t bodiesMax = 0, awakeMax = 0, hitches = 0;
        uint64_t allocationsTotal = 0, allocatedBytesTotal = 0, allocationsMax = 0;
        size_t worst = 0;
        std::map<std::string, ScopeTotals> scopes; // by the text of the name, because the same literal can exist in several places
        for (size_t i = 0; i < run.frameCount(); ++i) {
            const RunRecorder::Frame& frame = run.frame(i);
            const FrameSample& s = frame.sample;
            frameTimes.push_back(s.frameMs);
            if (s.frameMs > run.frame(worst).sample.frameMs) worst = i;
            stageTotals[0] += s.stages.events;
            stageTotals[1] += s.stages.entities;
            stageTotals[2] += s.stages.acquire;
            stageTotals[3] += s.stages.record;
            stageTotals[4] += s.stages.present;
            gpuTotal += s.gpuMs;
            drawCallsTotal += s.drawCalls;
            trianglesTotal += static_cast<double>(s.triangles);
            physicsStepTotal += s.physics.stepMs;
            physicsStepMax = std::max(physicsStepMax, s.physics.stepMs);
            bodiesMax = std::max(bodiesMax, s.physics.bodies);
            awakeMax = std::max(awakeMax, s.physics.awakeBodies);
            if (s.hitch) ++hitches;
            allocationsTotal += s.allocations;
            allocatedBytesTotal += s.allocatedBytes;
            allocationsMax = std::max(allocationsMax, s.allocations);
            for (const ProfileScopeRecord& scope : run.scopesOf(frame)) {
                ScopeTotals& totals = scopes[scope.name];
                ++totals.count;
                totals.totalMs += scope.durationMs;
                totals.maxMs = std::max(totals.maxMs, scope.durationMs);
                totals.allocations += scope.allocations;
            }
        }
        const size_t count = run.frameCount();

        Json summary;
        summary["engine"] = info.engineVersion;
        summary["backend"] = info.backend;
        summary["gpu"] = info.gpu;
        summary["settings"] = settingsToJson(info.settings);

        summary["frames"] = count;
        summary["warmupFramesSkipped"] = run.warmupSkipped();
        const RunRecorder::Frame& last = run.frame(count - 1);
        summary["durationSeconds"] = (last.startMs + last.sample.frameMs) / 1000.0;

        summary["frameMs"] = describe(frameTimes);
        Json fps;
        fps["average"] = fpsOf(summary["frameMs"]["average"].get<double>());
        fps["onePercentLow"] = fpsOf(summary["frameMs"]["onePercentLow"].get<double>());
        fps["pointOnePercentLow"] = fpsOf(summary["frameMs"]["pointOnePercentLow"].get<double>());
        summary["fps"] = fps;
        summary["worstFrame"] = {{"frame", run.frame(worst).sample.frame}, {"frameMs", run.frame(worst).sample.frameMs}};
        summary["hitches"] = hitches;

        summary["stagesMs"] = {{"events", average(stageTotals[0], count)}, {"entities", average(stageTotals[1], count)}, {"acquire", average(stageTotals[2], count)},
                               {"record", average(stageTotals[3], count)}, {"present", average(stageTotals[4], count)}};
        summary["gpuMs"] = average(gpuTotal, count);
        summary["drawCalls"] = average(drawCallsTotal, count);
        summary["triangles"] = average(trianglesTotal, count);
        summary["physics"] = {{"bodiesMax", bodiesMax}, {"awakeBodiesMax", awakeMax}, {"stepMsAverage", average(physicsStepTotal, count)}, {"stepMsMax", physicsStepMax}};
        // What the run allocated, when the build counts (see util/AllocationCounter.hpp): per frame, and for each scope below.
        summary["allocations"] = {{"counted", allocationsAreCounted()}, {"perFrame", average(static_cast<double>(allocationsTotal), count)}, {"bytesPerFrame", average(static_cast<double>(allocatedBytesTotal), count)}, {"maxPerFrame", allocationsMax}};
        const MemoryStats& peak = run.peakMemory();
        summary["peakMemoryBytes"] = {{"gpuUsed", peak.gpuUsed}, {"process", peak.process}, {"meshes", peak.meshBytes}, {"textures", peak.textureBytes}};

        // The scopes, the ones that cost most first.
        std::vector<std::pair<std::string, ScopeTotals>> ordered(scopes.begin(), scopes.end());
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.second.totalMs > b.second.totalMs; });
        Json list = Json::array();
        for (const auto& [name, totals] : ordered) {
            list.push_back({{"name", name},
                            {"count", totals.count},
                            {"totalMs", totals.totalMs},
                            {"averageMsPerFrame", totals.totalMs / static_cast<double>(count)},
                            {"maxMs", totals.maxMs},
                            {"allocations", totals.allocations},
                            {"allocationsPerFrame", static_cast<double>(totals.allocations) / static_cast<double>(count)}});
        }
        summary["scopes"] = list;
        return summary;
    }

    void saveProfile(const RunRecorder& run, const ProfileRunInfo& info, const std::filesystem::path& directory)
    {
        // The numbers first: they throw if nothing was recorded, before a folder is made for nothing.
        const Json summary = makeSummary(run, info);

        std::error_code problem;
        std::filesystem::create_directories(directory, problem);
        if (problem) throw std::runtime_error("Profile folder " + directory.string() + " cannot be made: " + problem.message());

        const auto write = [&](const char* name, const auto& body) {
            const std::filesystem::path path = directory / name;
            std::ofstream file(path);
            if (!file) throw std::runtime_error("Profile file " + path.string() + " cannot be written");
            body(file);
            file.flush();
            if (!file) throw std::runtime_error("Profile file " + path.string() + " cannot be written");
        };
        write("frames.csv", [&](std::ostream& file) { writeFramesCsv(run, file); });
        write("trace.json", [&](std::ostream& file) { writeChromeTrace(run, file); });
        write("summary.json", [&](std::ostream& file) { file << summary.dump(2) << '\n'; });
    }

} // Lens::Internal
