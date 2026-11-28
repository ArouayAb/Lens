#include "engine/overhead/OverheadResults.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <system_error>
#include "engine/overhead/OverheadAnalysis.hpp"
#include "util/files/JsonFile.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        Json toJson(const OverheadRecord& r)
        {
            return {{"scenario", r.scenario}, {"mode", r.mode}, {"date", r.date}, {"machine", r.machine}, {"meanMs", r.meanMs}, {"lowMs", r.lowMs}, {"highMs", r.highMs}, {"noiseMs", r.noiseMs}, {"pairs", r.pairs}};
        }

        OverheadRecord fromJson(const Json& j, const std::string& file)
        {
            const auto fail = [&](const char* what) { throw std::runtime_error("The overhead results " + file + ": " + what); };
            if (!j.is_object()) fail("a result is not an object");
            OverheadRecord r;
            try {
                r.scenario = j.at("scenario").get<std::string>();
                r.mode = j.at("mode").get<std::string>();
                r.date = j.at("date").get<std::string>();
                r.machine = j.at("machine").get<std::string>();
                r.meanMs = j.at("meanMs").get<double>();
                r.lowMs = j.at("lowMs").get<double>();
                r.highMs = j.at("highMs").get<double>();
                r.noiseMs = j.at("noiseMs").get<double>();
                r.pairs = j.at("pairs").get<size_t>();
            } catch (const Json::exception&) {
                fail("a result has a missing or wrong field (it needs scenario, mode, date, machine, meanMs, lowMs, highMs, noiseMs and pairs)");
            }
            return r;
        }

    } // namespace

    std::vector<OverheadRecord> readOverheadResults(const std::filesystem::path& path)
    {
        std::error_code ignored;
        if (!std::filesystem::exists(path, ignored)) return {};
        const std::string name = path.string();
        if (std::filesystem::file_size(path, ignored) > maxOverheadFileBytes) throw std::runtime_error("The overhead results " + name + " are larger than " + std::to_string(maxOverheadFileBytes) + " bytes");
        const Json document = readJsonFile(path, [&](const std::string& problem) { throw std::runtime_error("The overhead results " + name + " " + problem); });
        const auto found = document.find("results");
        if (found == document.end() || !found->is_array()) throw std::runtime_error("The overhead results " + name + " have no \"results\" list");
        if (found->size() > maxOverheadRecords) throw std::runtime_error("The overhead results " + name + " hold more than " + std::to_string(maxOverheadRecords) + " results");
        std::vector<OverheadRecord> records;
        for (const Json& entry : *found) records.push_back(fromJson(entry, name));
        return records;
    }

    void writeOverheadResults(const std::filesystem::path& path, const std::vector<OverheadRecord>& records)
    {
        if (records.size() > maxOverheadRecords) throw std::invalid_argument("Too many overhead results to write (more than " + std::to_string(maxOverheadRecords) + ")");
        if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
        Json list = Json::array();
        for (const OverheadRecord& record : records) list.push_back(toJson(record));
        std::ofstream out(path);
        out << Json{{"results", list}}.dump(2) << '\n';
        if (!out) throw std::runtime_error("The overhead results " + path.string() + " cannot be written");
    }

    const OverheadRecord* latestResult(const std::vector<OverheadRecord>& history, const std::string& scenario, const std::string& mode)
    {
        const auto found = std::find_if(history.rbegin(), history.rend(), [&](const OverheadRecord& r) { return r.scenario == scenario && r.mode == mode; });
        return found == history.rend() ? nullptr : &*found;
    }

    GateResult gateAgainstHistory(const OverheadRecord& current, const std::vector<OverheadRecord>& history)
    {
        const std::string label = current.scenario + "/" + current.mode;
        const OverheadRecord* previous = latestResult(history, current.scenario, current.mode);
        if (previous == nullptr) return {false, false, label + ": no earlier result to compare with; this one is the first"};
        const double noise = std::max({current.noiseMs, previous->noiseMs, minimumRegressionMs});
        const bool regressed = regressedAgainstHistory(current.meanMs, previous->meanMs, noise);
        return {regressed, true, label + ": " + std::to_string(current.meanMs) + " ms now, " + std::to_string(previous->meanMs) + " ms on " + previous->date + ", noise floor " + std::to_string(noise) + " ms: " + (regressed ? "REGRESSED" : "ok")};
    }

} // Lens::Internal
