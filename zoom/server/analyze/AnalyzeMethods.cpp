#include "zoom/server/analyze/AnalyzeMethods.hpp"

#include "zoom/server/analyze/AnalyzeParams.hpp"
#include "zoom/server/analyze/Thumbnails.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        constexpr double defaultThreshold = 0.05; // a change of brightness of 5% of the range, in one cell, from one frame to the next
        constexpr size_t defaultRegionLimit = 20;
        constexpr size_t largestRegionLimit = 200;

        Json infoJson(const ThumbnailInfo& info)
        {
            Json out = {{"columns", info.columns}, {"rows", info.rows}, {"count", info.count}, {"on", info.on}};
            if (info.oldest) out["oldest"] = uint64Text(*info.oldest);
            if (info.newest) out["newest"] = uint64Text(*info.newest);
            return out;
        }

        void addThumbnails(MethodTable& table, ThumbnailHost& host)
        {
            table.addCore(makeMethod("analyze.thumbnails", "Says which frame thumbnails the engine remembers: the size of the grid, how many frames, the oldest and the newest, and whether a thumbnail is being made now. Thumbnails are made from the inspect mode Watch (and while the topic frame.thumbnail is on).", Role::Observer,
                                     Json::parse(R"({"type":"object","additionalProperties":false,"properties":{}})"),
                                     Json::parse(R"({"type":"object","required":["columns","rows","count","on"],"properties":{"columns":{"type":"integer"},"rows":{"type":"integer"},"count":{"type":"integer"},"on":{"type":"boolean"},"oldest":{"type":"string","format":"uint64"},"newest":{"type":"string","format":"uint64"}}})"),
                                     Json::parse(R"([{"params":{},"result":{"columns":64,"rows":36,"count":600,"on":true,"oldest":"100","newest":"699"}}])"), {ErrorCode::Unsupported}, [&host](const Request&, CallContext&) {
                                         if (const std::string why = host.unsupportedReason(); !why.empty()) throw MethodError(ErrorCode::Unsupported, why);
                                         return HandlerResult{infoJson(host.info()), {}, false};
                                     }));
        }

        Json cellJson(const CellChange& cell)
        {
            Json jumps = Json::array();
            for (const uint64_t frame : cell.jumps) jumps.push_back(uint64Text(frame));
            return {{"x", cell.x}, {"y", cell.y}, {"maxChange", cell.maxChange}, {"frame", uint64Text(cell.frame)}, {"typicalChange", cell.typicalChange}, {"jumpCount", cell.jumpCount}, {"jumps", std::move(jumps)}};
        }

        Json temporalJson(const TemporalResult& result, const Range& range, double threshold)
        {
            Json cells = Json::array();
            for (const CellChange& cell : result.cells) cells.push_back(cellJson(cell));
            Json frames = Json::array();
            for (const FrameChange& frame : result.frames) frames.push_back({{"frame", uint64Text(frame.frame)}, {"cells", frame.cells}, {"maxChange", frame.maxChange}});
            return {{"from", uint64Text(range.from)}, {"to", uint64Text(range.to)}, {"grid", {{"columns", result.grid.columns}, {"rows", result.grid.rows}}}, {"threshold", threshold}, {"framesLooked", result.framesLooked},
                    {"changesLooked", result.changesLooked}, {"jumpFrames", std::move(frames)}, {"cells", std::move(cells)}, {"cellsOver", result.cellsOver}, {"framesOver", result.framesOver},
                    {"truncated", result.cellsOver > result.cells.size() || result.framesOver > result.frames.size()}};
        }

        void addTemporal(MethodTable& table, ThumbnailHost& host)
        {
            const Json params = {{"type", "object"}, {"additionalProperties", false},
                                 {"properties", {{"from", frameSchema("the first frame (default: the oldest remembered)")}, {"to", frameSchema("the last frame (default: the newest)")}, {"grid", gridSchema("look at the picture in this many cells (default: the thumbnail's own grid; not more than that)")},
                                                 {"threshold", {{"type", "number"}, {"minimum", 0}, {"maximum", 1}, {"description", "the change of a cell's brightness (0 to 1) from one frame to the next that counts as a jump (default 0.05)"}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["from","to","grid","threshold","framesLooked","changesLooked","jumpFrames","cells","truncated"],"properties":{"from":{"type":"string"},"to":{"type":"string"},"grid":{"type":"object"},"threshold":{"type":"number"},"framesLooked":{"type":"integer"},"changesLooked":{"type":"integer"},"jumpFrames":{"type":"array","items":{"type":"object"}},"cells":{"type":"array","items":{"type":"object"}},"cellsOver":{"type":"integer"},"framesOver":{"type":"integer"},"truncated":{"type":"boolean"}}})");
            const Json example = {{"from", "100"}, {"to", "160"}, {"grid", {{"columns", 64}, {"rows", 36}}}, {"threshold", 0.05}, {"framesLooked", 61}, {"changesLooked", 60}, {"truncated", false}, {"cellsOver", 1}, {"framesOver", 1},
                                  {"jumpFrames", {{{"frame", "131"}, {"cells", 1}, {"maxChange", 0.3}}}}, {"cells", {{{"x", 20}, {"y", 12}, {"maxChange", 0.3}, {"frame", "131"}, {"typicalChange", 0.0}, {"jumpCount", 1}, {"jumps", {"131"}}}}}};
            table.addCore(makeMethod("analyze.temporal", "Finds where and when the picture jumped, by numbers: for each cell of a grid, the largest change of brightness from one frame to the next, and the frames in which it jumped. A jump is a change over the threshold that is also several times "
                                     "what the cell changes by as a rule: a smooth move of the camera changes every cell a little all the time and reports nothing, a light that turns on reports its cell and its frame. Works on the thumbnails of the frames the engine remembers.",
                                     Role::Observer, params, result, Json::array({{{"params", {{"from", "100"}, {"to", "160"}, {"threshold", 0.05}}}, {"result", example}}}), {ErrorCode::Unsupported, ErrorCode::BadParams}, [&host](const Request& request, CallContext&) {
                                         const ThumbnailInfo info = availableThumbnails(host);
                                         const Range range = rangeOf(request.params, info);
                                         const GridSize grid = gridParam(request.params, info);
                                         const double threshold = request.params.value("threshold", defaultThreshold);
                                         const ThumbnailSet set = host.fetch(range.from, range.to);
                                         return HandlerResult{temporalJson(analyzeTemporal(set, grid, threshold), range, threshold), {}, false};
                                     }));
        }

        ThumbnailSet frameOf(const ThumbnailHost& host, uint64_t frame, const char* name)
        {
            ThumbnailSet set = host.fetch(frame, frame);
            if (set.frames.empty()) throw MethodError(ErrorCode::BadParams, std::string("the frame ") + name + " (" + std::to_string(frame) + ") is not remembered: analyze.thumbnails says which frames are");
            return set;
        }

        void addDiff(MethodTable& table, ThumbnailHost& host)
        {
            const Json params = {{"type", "object"}, {"required", {"a", "b"}}, {"additionalProperties", false},
                                 {"properties", {{"a", frameSchema("the first frame")}, {"b", frameSchema("the second frame; differences are b minus a")}, {"grid", gridSchema("compare in this many regions (default: the thumbnail's own grid; not more than that)")},
                                                 {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", largestRegionLimit}, {"description", "how many regions to list, the ones that differ most first (default 20)"}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["a","b","grid","meanLumaChange","maxLumaChange","regionsOver","regions"],"properties":{"a":{"type":"string"},"b":{"type":"string"},"grid":{"type":"object"},"meanLumaChange":{"type":"number"},"maxLumaChange":{"type":"number"},"regionsOver":{"type":"integer"},"regions":{"type":"array","items":{"type":"object"}}}})");
            const Json example = {{"a", "100"}, {"b", "131"}, {"grid", {{"columns", 64}, {"rows", 36}}}, {"meanLumaChange", 0.0001}, {"maxLumaChange", 0.3}, {"regionsOver", 3}, {"regions", {{{"x", 20}, {"y", 12}, {"lumaChange", 0.3}, {"colorChange", 0.35}}}}};
            table.addCore(makeMethod("analyze.diff", "Compares two frames by number, region by region: how much each region of a grid changed in brightness and in its most changed colour channel, the regions that changed most first. Works on the thumbnails.", Role::Observer, params, result,
                                     Json::array({{{"params", {{"a", "100"}, {"b", "131"}}}, {"result", example}}}), {ErrorCode::Unsupported, ErrorCode::BadParams}, [&host](const Request& request, CallContext&) {
                                         const ThumbnailInfo info = availableThumbnails(host);
                                         const uint64_t a = *frameParam(request.params, "a");
                                         const uint64_t b = *frameParam(request.params, "b");
                                         const GridSize grid = gridParam(request.params, info);
                                         const ThumbnailSet setA = frameOf(host, a, "a");
                                         const ThumbnailSet setB = frameOf(host, b, "b");
                                         const DiffResult diff = diffGrids(setA.grid(0), setB.grid(0), setA.columns, setA.rows, grid, request.params.value("limit", defaultRegionLimit));
                                         Json regions = Json::array();
                                         for (const RegionDifference& region : diff.regions) regions.push_back({{"x", region.x}, {"y", region.y}, {"lumaChange", region.lumaChange}, {"colorChange", region.colorChange}});
                                         return HandlerResult{{{"a", uint64Text(a)}, {"b", uint64Text(b)}, {"grid", {{"columns", grid.columns}, {"rows", grid.rows}}}, {"meanLumaChange", diff.meanLumaChange}, {"maxLumaChange", diff.maxLumaChange}, {"regionsOver", diff.regionsOver}, {"regions", std::move(regions)}}, {}, false};
                                     }));
        }

    } // namespace

    void registerAnalyzeMethods(MethodTable& table, ThumbnailHost& thumbnails)
    {
        addThumbnails(table, thumbnails);
        addTemporal(table, thumbnails);
        addDiff(table, thumbnails);
    }

} // Zoom
