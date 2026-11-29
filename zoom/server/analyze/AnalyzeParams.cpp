#include "zoom/server/analyze/AnalyzeParams.hpp"

#include "zoom/server/methods/Methods.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        constexpr uint32_t largestGridSide = 256; // the schema's limit; the thumbnail's own size is the real one

    } // namespace

    std::optional<uint64_t> frameParam(const Json& params, const char* key)
    {
        if (!params.contains(key)) return std::nullopt;
        uint64_t frame = 0;
        if (!parseUint64Text(params[key].get<std::string>(), frame)) throw MethodError(ErrorCode::BadParams, std::string(key) + " is not a frame number: write it as text of digits, such as \"120\"");
        return frame;
    }

    Json frameSchema(const char* what)
    {
        return {{"type", "string"}, {"format", "uint64"}, {"description", what}};
    }

    Json gridSchema(const char* what)
    {
        const Json side = {{"type", "integer"}, {"minimum", 1}, {"maximum", largestGridSide}};
        return {{"type", "object"}, {"required", {"columns", "rows"}}, {"additionalProperties", false}, {"properties", {{"columns", side}, {"rows", side}}}, {"description", what}};
    }

    GridSize gridParam(const Json& params, const ThumbnailInfo& info)
    {
        if (!params.contains("grid")) return {info.columns, info.rows};
        const GridSize grid{params["grid"]["columns"].get<uint32_t>(), params["grid"]["rows"].get<uint32_t>()};
        if (grid.columns > info.columns || grid.rows > info.rows) {
            throw MethodError(ErrorCode::BadParams, "the grid is " + std::to_string(grid.columns) + " by " + std::to_string(grid.rows) + " but the thumbnails are " + std::to_string(info.columns) + " by " + std::to_string(info.rows) + ": ask for a grid that is not larger",
                              {{"thumbnail", {{"columns", info.columns}, {"rows", info.rows}}}});
        }
        return grid;
    }

    ThumbnailInfo availableThumbnails(const ThumbnailHost& host)
    {
        if (const std::string why = host.unsupportedReason(); !why.empty()) throw MethodError(ErrorCode::Unsupported, why);
        ThumbnailInfo info = host.info();
        if (info.count == 0) {
            throw MethodError(ErrorCode::Unsupported, info.on ? "no frame has been thumbnailed yet: let the engine draw a few frames (session.step) and ask again"
                                                              : "no thumbnails are being made: set the inspect mode to Watch (session.setInspectMode {mode: \"Watch\"}), or turn the topic frame.thumbnail on (trace.enable), and let the engine draw frames");
        }
        return info;
    }

    Range rangeOf(const Json& params, const ThumbnailInfo& info)
    {
        Range range{*info.oldest, *info.newest};
        if (const auto from = frameParam(params, "from")) range.from = *from;
        if (const auto to = frameParam(params, "to")) range.to = *to;
        if (range.from > range.to) throw MethodError(ErrorCode::BadParams, "from is after to: the range is empty");
        return range;
    }

} // Zoom
