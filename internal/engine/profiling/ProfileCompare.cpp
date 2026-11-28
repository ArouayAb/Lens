#include "engine/profiling/ProfileCompare.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // A number of the summary: where it is and how it is shown. Less is better for all of them.
        struct Metric {
            const char* name;
            const char* path[2]; // the key, and the key inside it (or null)
            const char* unit;
        };
        constexpr Metric metrics[] = {
            {"frameMs.average", {"frameMs", "average"}, "ms"},
            {"frameMs.median", {"frameMs", "median"}, "ms"},
            {"frameMs.onePercentLow", {"frameMs", "onePercentLow"}, "ms"},
            {"frameMs.pointOnePercentLow", {"frameMs", "pointOnePercentLow"}, "ms"},
            {"frameMs.maximum", {"frameMs", "maximum"}, "ms"},
            {"stagesMs.events", {"stagesMs", "events"}, "ms"},
            {"stagesMs.entities", {"stagesMs", "entities"}, "ms"},
            {"stagesMs.acquire", {"stagesMs", "acquire"}, "ms"},
            {"stagesMs.record", {"stagesMs", "record"}, "ms"},
            {"stagesMs.present", {"stagesMs", "present"}, "ms"},
            {"gpuMs", {"gpuMs", nullptr}, "ms"},
            {"drawCalls", {"drawCalls", nullptr}, ""},
            {"triangles", {"triangles", nullptr}, ""},
            {"physics.stepMsAverage", {"physics", "stepMsAverage"}, "ms"},
            {"physics.stepMsMax", {"physics", "stepMsMax"}, "ms"},
            {"peakMemoryBytes.gpuUsed", {"peakMemoryBytes", "gpuUsed"}, "bytes"},
            {"peakMemoryBytes.process", {"peakMemoryBytes", "process"}, "bytes"},
            {"allocations.perFrame", {"allocations", "perFrame"}, ""},
            {"allocations.bytesPerFrame", {"allocations", "bytesPerFrame"}, "bytes"},
        };

        const Json* find(const Json& summary, const Metric& metric)
        {
            if (!summary.is_object() || !summary.contains(metric.path[0])) return nullptr;
            // The allocation numbers mean something only if the run was made by a build that counts them (otherwise they are all 0).
            if (std::string(metric.path[0]) == "allocations") {
                const Json& counted = summary["allocations"].is_object() && summary["allocations"].contains("counted") ? summary["allocations"]["counted"] : Json(false);
                if (!counted.is_boolean() || !counted.get<bool>()) return nullptr;
            }
            const Json& first = summary[metric.path[0]];
            const Json* value = &first;
            if (metric.path[1] != nullptr) {
                if (!first.is_object() || !first.contains(metric.path[1])) return nullptr;
                value = &first[metric.path[1]];
            }
            return value->is_number() ? value : nullptr;
        }

        double percentChange(double baseline, double current)
        {
            if (baseline == 0.0) return current == 0.0 ? 0.0 : 100.0;
            return (current - baseline) / baseline * 100.0;
        }

        CompareRow makeRow(std::string name, const char* unit, double baseline, double current, bool gated, const CompareOptions& options)
        {
            CompareRow row;
            row.metric = std::move(name);
            row.unit = unit;
            row.baseline = baseline;
            row.current = current;
            row.changePercent = percentChange(baseline, current);
            row.gated = gated;
            const bool isTime = row.unit == "ms";
            const bool moved = !isTime || std::abs(current - baseline) >= options.minChangeMs;
            row.regressed = gated && row.changePercent > options.maxRegressPercent && moved;
            return row;
        }

        // Every leaf of a JSON object as "a.b.c" with its value as text, so two sets of settings can be compared key by key.
        void flatten(const Json& value, const std::string& prefix, std::map<std::string, std::string>& out)
        {
            if (value.is_object()) {
                for (const auto& [key, inner] : value.items()) flatten(inner, prefix.empty() ? key : prefix + "." + key, out);
            } else {
                out[prefix] = value.dump();
            }
        }

        std::string textOf(const Json& summary, const char* key)
        {
            return summary.contains(key) && summary[key].is_string() ? summary[key].get<std::string>() : std::string();
        }

        // What differs between the two runs besides the numbers. Returns whether the setup (backend, GPU, settings) differs, which makes the numbers hard to compare.
        bool compareSetup(const Json& baseline, const Json& current, std::vector<std::string>& notes)
        {
            bool differs = false;
            for (const char* key : {"backend", "gpu"}) {
                if (textOf(baseline, key) != textOf(current, key)) {
                    notes.push_back(std::format("{} differs: {} / {}", key, textOf(baseline, key), textOf(current, key)));
                    differs = true;
                }
            }
            if (textOf(baseline, "engine") != textOf(current, "engine")) {
                notes.push_back(std::format("engine version differs: {} / {}", textOf(baseline, "engine"), textOf(current, "engine")));
            }
            std::map<std::string, std::string> before, after;
            if (baseline.contains("settings")) flatten(baseline["settings"], "", before);
            if (current.contains("settings")) flatten(current["settings"], "", after);
            std::set<std::string> keys;
            for (const auto& entry : before) keys.insert(entry.first);
            for (const auto& entry : after) keys.insert(entry.first);
            for (const std::string& key : keys) {
                const auto a = before.find(key);
                const auto b = after.find(key);
                const std::string from = a != before.end() ? a->second : "(none)";
                const std::string to = b != after.end() ? b->second : "(none)";
                // What the developer tools do is not what is being measured: the profiler is on in both, and the overlay is not a cost of the game.
                if (from != to && key.rfind("developer.", 0) != 0) {
                    notes.push_back(std::format("setting {} differs: {} / {}", key, from, to));
                    differs = true;
                }
            }
            if (baseline.contains("frames") && current.contains("frames") && baseline["frames"] != current["frames"]) {
                notes.push_back(std::format("the runs have different lengths: {} and {} frames", baseline["frames"].dump(), current["frames"].dump()));
            }
            return differs;
        }

        const CompareRow* rowOf(const std::vector<CompareRow>& rows, const char* metric)
        {
            for (const CompareRow& row : rows) {
                if (row.metric == metric) return &row;
            }
            return nullptr;
        }

        // The GPU's time is the control of a comparison: when the two runs drew exactly the same (the same draw calls and triangles), nothing the program did can change how long the GPU took, so if it
        // did, the machine was in another state when one of them was made (power, heat, other programs). That has happened here more than once, and the frame times are then not comparable.
        bool compareMachine(const std::vector<CompareRow>& rows, const CompareOptions& options, std::vector<std::string>& notes)
        {
            const CompareRow* gpu = rowOf(rows, "gpuMs");
            const CompareRow* draws = rowOf(rows, "drawCalls");
            const CompareRow* triangles = rowOf(rows, "triangles");
            if (gpu == nullptr || draws == nullptr || triangles == nullptr) return false;
            if (draws->baseline != draws->current || triangles->baseline != triangles->current) return false; // not the same work: a different GPU time is expected
            if (gpu->baseline <= 0.0 || std::abs(gpu->changePercent) <= options.maxRegressPercent || std::abs(gpu->current - gpu->baseline) < options.minChangeMs) return false;
            notes.push_back(std::format("the GPU did the same work ({:.0f} draw calls, {:.0f} triangles) but its time changed by {:+.0f}% ({:.2f} to {:.2f} ms): the machine was in another state when one of the "
                                        "runs was made (power, heat, other programs), so the frame times are not comparable. Record both again, one after the other",
                                        draws->current, triangles->current, gpu->changePercent, gpu->baseline, gpu->current));
            return true;
        }

        std::string formatValue(double value, const std::string& unit)
        {
            if (unit == "bytes") {
                constexpr double mega = 1024.0 * 1024.0;
                return std::format("{:.1f} MB", value / mega);
            }
            if (unit == "ms") return std::format("{:.3f} ms", value);
            return std::format("{:.0f}", value);
        }

        std::string formatChange(const CompareRow& row)
        {
            if (row.baseline == 0.0 && row.current != 0.0) return "new";
            if (row.baseline == 0.0) return "0%";
            return std::format("{:+.1f}%", row.changePercent);
        }

        double toNumber(const std::string& option, const std::string& value)
        {
            size_t used = 0;
            double number = 0.0;
            try {
                number = std::stod(value, &used);
            } catch (const std::exception&) {
                used = 0;
            }
            if (used == 0 || used != value.size() || !std::isfinite(number)) throw std::invalid_argument(option + " needs a number, not '" + value + "'");
            return number;
        }

    } // namespace

    Json readSummary(const std::filesystem::path& path)
    {
        std::filesystem::path file = path;
        std::error_code ignored;
        if (std::filesystem::is_directory(file, ignored)) file /= "summary.json";
        std::ifstream stream(file);
        if (!stream) throw std::runtime_error("Summary " + file.string() + " cannot be opened");
        Json summary = Json::parse(stream, nullptr, false);
        if (summary.is_discarded()) throw std::runtime_error("Summary " + file.string() + " is not valid JSON");
        if (!summary.is_object() || !summary.contains("frameMs")) throw std::runtime_error("Summary " + file.string() + " is not a profile summary (it has no frameMs)");
        return summary;
    }

    Comparison compareSummaries(const Json& baseline, const Json& current, const CompareOptions& options)
    {
        std::set<std::string> known;
        for (const Metric& metric : metrics) known.insert(metric.name);
        for (const std::string& name : options.gate) {
            if (known.find(name) == known.end()) throw std::invalid_argument("--gate: '" + name + "' is not a number of the summary (try frameMs.average, gpuMs, stagesMs.record)");
        }
        const auto gated = [&](const std::string& name) { return std::find(options.gate.begin(), options.gate.end(), name) != options.gate.end(); };

        Comparison comparison;
        for (const Metric& metric : metrics) {
            const Json* before = find(baseline, metric);
            const Json* after = find(current, metric);
            if (before == nullptr || after == nullptr) continue; // a number one of the runs does not have is not compared
            comparison.rows.push_back(makeRow(metric.name, metric.unit, before->get<double>(), after->get<double>(), gated(metric.name), options));
        }

        // The scopes that cost most in either run.
        std::map<std::string, std::pair<double, double>> scopes;
        const auto collect = [&](const Json& summary, bool isCurrent) {
            if (!summary.contains("scopes") || !summary["scopes"].is_array()) return;
            for (const Json& scope : summary["scopes"]) {
                if (!scope.contains("name") || !scope.contains("averageMsPerFrame")) continue;
                double& slot = isCurrent ? scopes[scope["name"].get<std::string>()].second : scopes[scope["name"].get<std::string>()].first;
                slot = scope["averageMsPerFrame"].get<double>();
            }
        };
        collect(baseline, false);
        collect(current, true);
        std::vector<std::pair<std::string, std::pair<double, double>>> ordered(scopes.begin(), scopes.end());
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return std::max(a.second.first, a.second.second) > std::max(b.second.first, b.second.second); });
        if (ordered.size() > options.scopes) ordered.resize(options.scopes);
        for (const auto& [name, times] : ordered) comparison.rows.push_back(makeRow("scope: " + name, "ms", times.first, times.second, false, options));

        comparison.setupDiffers = compareSetup(baseline, current, comparison.notes);
        comparison.machineDiffers = compareMachine(comparison.rows, options, comparison.notes);
        for (const CompareRow& row : comparison.rows) comparison.regressed = comparison.regressed || row.regressed;
        return comparison;
    }

    std::string formatComparison(const Comparison& comparison, const CompareOptions& options)
    {
        size_t width = 6;
        for (const CompareRow& row : comparison.rows) width = std::max(width, row.metric.size());

        std::string text = std::format("{:<{}}  {:>14}  {:>14}  {:>8}\n", "metric", width, "baseline", "current", "change");
        for (const CompareRow& row : comparison.rows) {
            std::string mark;
            if (row.regressed) mark = "  REGRESSED";
            else if (row.gated) mark = "  (gated)";
            else if (row.changePercent >= options.maxRegressPercent && (row.unit != "ms" || row.current - row.baseline >= options.minChangeMs)) mark = "  worse";
            else if (row.changePercent <= -options.maxRegressPercent && (row.unit != "ms" || row.baseline - row.current >= options.minChangeMs)) mark = "  better";
            text += std::format("{:<{}}  {:>14}  {:>14}  {:>8}{}\n", row.metric, width, formatValue(row.baseline, row.unit), formatValue(row.current, row.unit),
                                formatChange(row), mark);
        }
        for (const std::string& note : comparison.notes) text += "note: " + note + "\n";
        text += comparison.regressed ? std::format("FAILED: a gated number rose by more than {:.1f}%\n", options.maxRegressPercent)
                                     : std::format("ok: no gated number rose by more than {:.1f}%\n", options.maxRegressPercent);
        if (comparison.machineDiffers) text += "but the machine behaved differently in the two runs (see the note about the GPU): this result may not be a real change\n";
        return text;
    }

    CompareArguments parseCompareArguments(const std::vector<std::string>& arguments)
    {
        CompareArguments parsed;
        std::vector<std::string> files;
        for (size_t i = 0; i < arguments.size(); ++i) {
            std::string name = arguments[i];
            std::string inlineValue;
            bool hasInlineValue = false;
            if (name.rfind("--", 0) == 0) {
                if (const size_t equals = name.find('='); equals != std::string::npos) {
                    inlineValue = name.substr(equals + 1);
                    name = name.substr(0, equals);
                    hasInlineValue = true;
                }
            }
            const auto value = [&]() -> std::string {
                if (hasInlineValue) return inlineValue;
                if (i + 1 >= arguments.size()) throw std::invalid_argument(name + " needs a value");
                return arguments[++i];
            };

            if (name == "--help" || name == "-h") parsed.help = true;
            else if (name == "--max-regress") {
                parsed.options.maxRegressPercent = toNumber(name, value());
                if (parsed.options.maxRegressPercent < 0.0) throw std::invalid_argument("--max-regress needs a number that is not negative");
            } else if (name == "--min-change-ms") {
                parsed.options.minChangeMs = toNumber(name, value());
                if (parsed.options.minChangeMs < 0.0) throw std::invalid_argument("--min-change-ms needs a number that is not negative");
            } else if (name == "--scopes") {
                const double count = toNumber(name, value());
                if (count < 0.0 || count != std::floor(count)) throw std::invalid_argument("--scopes needs a whole number that is not negative");
                parsed.options.scopes = static_cast<size_t>(count);
            } else if (name == "--gate") {
                parsed.options.gate.clear();
                const std::string list = value();
                size_t start = 0;
                while (start <= list.size()) {
                    const size_t comma = list.find(',', start);
                    const std::string item = list.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
                    if (!item.empty()) parsed.options.gate.push_back(item);
                    if (comma == std::string::npos) break;
                    start = comma + 1;
                }
            } else if (name == "--strict-setup") {
                parsed.options.strictSetup = true;
            } else if (name.rfind("--", 0) == 0 || name == "-h") {
                throw std::invalid_argument("unknown option " + name);
            } else {
                files.push_back(arguments[i]);
            }
        }
        if (parsed.help) return parsed;
        if (files.size() != 2) throw std::invalid_argument("two runs are needed: the baseline and the current one (a summary.json, or the folder that holds it)");
        parsed.baseline = files[0];
        parsed.current = files[1];
        return parsed;
    }

    std::string compareUsage()
    {
        return "usage: lens_profile_compare BASELINE CURRENT [options]\n"
               "Compares two saved runs (summary.json, or the folder that holds it, from --profile-out). Exit code: 0 the current run is as good, 1 a gated number\n"
               "rose too much, 2 a usage error or a file that cannot be read, 3 the runs were made on another setup and --strict-setup was given.\n"
               "  --max-regress PERCENT  how much a gated number may rise before it fails (default 10)\n"
               "  --min-change-ms MS     a time that moved by less than this is noise (default 0.05)\n"
               "  --gate NAME,NAME       the numbers that can fail the comparison (default frameMs.average,frameMs.median), by their name in the table\n"
               "  --scopes N             how many scopes to list, the most expensive (default 8)\n"
               "  --strict-setup         another GPU, backend or settings, or a machine that behaved differently (the GPU took a different time for the same drawing), is an error, not a note\n"
               "  --help                 this text\n";
    }

} // Lens::Internal
