#include "zoom/server/capture/CaptureMethods.hpp"

#include <algorithm>
#include <stdexcept>
#include "zoom/server/capture/Image.hpp"
#include "zoom/server/capture/Statistics.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // How big a picture may be asked for, and the box a picture is brought down into when no size is asked (a big window is not drawn at its full size by default: the picture is for looking at).
        constexpr uint32_t smallestSide = 16;
        constexpr uint32_t largestSide = 4096;
        constexpr uint32_t defaultBoxWidth = 1920;
        constexpr uint32_t defaultBoxHeight = 1080;
        constexpr uint32_t statisticCount = 5; // mean, min, max, p50, p99: a list of more is a mistake

        Json sideSchema(const char* what)
        {
            return {{"type", "integer"}, {"minimum", smallestSide}, {"maximum", largestSide}, {"description", what}};
        }

        Json rectSchema()
        {
            const Json coordinate = {{"type", "integer"}, {"minimum", 0}, {"maximum", largestSide}};
            const Json extent = {{"type", "integer"}, {"minimum", 1}, {"maximum", largestSide}};
            return {{"type", "object"}, {"required", {"x", "y", "width", "height"}}, {"additionalProperties", false}, {"properties", {{"x", coordinate}, {"y", coordinate}, {"width", extent}, {"height", extent}}}};
        }

        // The params of a method that draws: the size of the picture (all coordinates in the method are in that picture), and what the method adds.
        Json paramsWith(const Json& extra, const std::vector<std::string>& required = {})
        {
            Json properties = {{"width", sideSchema("the width of the picture to draw, in pixels; all coordinates are in this picture (default: the window's, brought down to fit 1920 by 1080)")},
                               {"height", sideSchema("the height of the picture to draw, in pixels (default: the window's, brought down to fit 1920 by 1080)")}};
            for (const auto& [key, value] : extra.items()) properties[key] = value;
            Json schema = {{"type", "object"}, {"additionalProperties", false}, {"properties", properties}};
            if (!required.empty()) schema["required"] = required;
            return schema;
        }

        Rect rectOf(const Json& value)
        {
            return {value["x"].get<uint32_t>(), value["y"].get<uint32_t>(), value["width"].get<uint32_t>(), value["height"].get<uint32_t>()};
        }

        Json rectJson(const Rect& rect) { return {{"x", rect.x}, {"y", rect.y}, {"width", rect.width}, {"height", rect.height}}; }

        // The size to draw at when a call gives none: the engine's own size, brought down (keeping its shape) to fit the default box, and never below the smallest picture.
        Size defaultPicture(Size window)
        {
            if (window.width > defaultBoxWidth || window.height > defaultBoxHeight) {
                const double scale = std::min(static_cast<double>(defaultBoxWidth) / window.width, static_cast<double>(defaultBoxHeight) / window.height);
                window.width = static_cast<uint32_t>(window.width * scale);
                window.height = static_cast<uint32_t>(window.height * scale);
            }
            return {std::max(window.width, smallestSide), std::max(window.height, smallestSide)};
        }

        // The picture the call asks for, drawn now. The size comes validated by the schema; where the engine cannot draw, the call is refused as `unsupported`.
        Image captured(FrameHost& frames, const Json& params)
        {
            if (const std::string why = frames.unsupportedReason(); !why.empty()) throw MethodError(ErrorCode::Unsupported, why);
            const Size fallback = defaultPicture(frames.defaultSize());
            const uint32_t width = params.contains("width") ? params["width"].get<uint32_t>() : fallback.width;
            const uint32_t height = params.contains("height") ? params["height"].get<uint32_t>() : fallback.height;
            try {
                return frames.capture(width, height);
            } catch (const std::exception& error) {
                throw MethodError(ErrorCode::Internal, std::string("the picture could not be drawn: ") + error.what());
            }
        }

        Rect checkedRect(const Image& image, const Json& value, const char* what)
        {
            const Rect rect = rectOf(value);
            if (!contains(image, rect)) {
                throw MethodError(ErrorCode::BadParams, std::string(what) + " (x " + std::to_string(rect.x) + ", y " + std::to_string(rect.y) + ", " + std::to_string(rect.width) + " by " + std::to_string(rect.height) + ") is not inside the picture, which is " +
                                                            std::to_string(image.width) + " by " + std::to_string(image.height) + ": ask for a rectangle inside it, or a bigger picture with width and height",
                                  {{"picture", {{"width", image.width}, {"height", image.height}}}});
            }
            return rect;
        }

        Channel channelOf(const std::string& name) { return name == "r" ? Channel::Red : name == "g" ? Channel::Green : name == "b" ? Channel::Blue : Channel::Luma; }

        void addCaptureFrame(MethodTable& table, SessionHost& session, FrameHost& frames)
        {
            table.addCore(makeMethod(
                "capture.frame", "Draws the scene as it is now into a picture and returns it as a PNG (an image the client can look at). With `region` only that part of the picture is returned. It is a render of the scene, not the window's own pixels.", Role::Observer,
                paramsWith({{"region", rectSchema()}}),
                Json::parse(R"json({"type":"object","required":["width","height","source","image","frame"],"properties":{"width":{"type":"integer"},"height":{"type":"integer"},"source":{"type":"object"},"image":{"type":"object"},"frame":{"type":"string","format":"uint64"}}})json"),
                Json::parse(R"json([{"params":{"width":640,"height":360},"result":{"width":640,"height":360,"source":{"width":640,"height":360},"image":{"blob":0},"frame":"120"}}])json"), {ErrorCode::Unsupported, ErrorCode::TooLarge},
                [&session, &frames](const Request& request, CallContext&) {
                    const Image full = captured(frames, request.params);
                    const Image shown = request.params.contains("region") ? crop(full, checkedRect(full, request.params["region"], "the region")) : full;
                    HandlerResult result;
                    result.result = {{"width", shown.width}, {"height", shown.height}, {"source", {{"width", full.width}, {"height", full.height}}}, {"image", {{"blob", 0}}}, {"frame", uint64Text(session.frame())}};
                    result.blobs.push_back({"image/png", frames.encodePng(shown)});
                    return result;
                }));
        }

        void addMeasurePixel(MethodTable& table, SessionHost& session, FrameHost& frames)
        {
            const Json coordinate = {{"type", "integer"}, {"minimum", 0}, {"maximum", largestSide}};
            table.addCore(makeMethod(
                "measure.pixel", "The colour of one pixel of the picture as the scene looks now: its red, green, blue and alpha (0 to 255) and its brightness (luma, 0 to 1), as encoded and as light.", Role::Observer,
                paramsWith({{"x", coordinate}, {"y", coordinate}}, {"x", "y"}),
                Json::parse(R"json({"type":"object","required":["x","y","rgba","luma","lumaLinear","frame"],"properties":{"x":{"type":"integer"},"y":{"type":"integer"},"rgba":{"type":"array","items":{"type":"integer"}},"luma":{"type":"number"},"lumaLinear":{"type":"number"},"frame":{"type":"string","format":"uint64"}}})json"),
                Json::parse(R"json([{"params":{"x":10,"y":20},"result":{"x":10,"y":20,"rgba":[120,130,140,255],"luma":0.5,"lumaLinear":0.21,"frame":"120"}}])json"), {ErrorCode::Unsupported, ErrorCode::BadParams},
                [&session, &frames](const Request& request, CallContext&) {
                    const Image image = captured(frames, request.params);
                    const Rect at = checkedRect(image, {{"x", request.params["x"]}, {"y", request.params["y"]}, {"width", 1}, {"height", 1}}, "the pixel");
                    const auto pixel = pixelAt(image, at.x, at.y);
                    HandlerResult result;
                    result.result = {{"x", at.x}, {"y", at.y}, {"rgba", Json::array({pixel[0], pixel[1], pixel[2], pixel[3]})}, {"luma", valueOf(pixel, Channel::Luma, Space::Srgb)}, {"lumaLinear", valueOf(pixel, Channel::Luma, Space::Linear)},
                                     {"frame", uint64Text(session.frame())}};
                    return result;
                }));
        }

        void addMeasureRegion(MethodTable& table, SessionHost& session, FrameHost& frames)
        {
            const Json stats = {{"type", "array"}, {"items", {{"enum", {"mean", "min", "max", "p50", "p99"}}}}, {"minItems", 1}, {"maxItems", statisticCount}, {"description", "which numbers to give (default: all)"}};
            table.addCore(makeMethod(
                "measure.region", "Measures a rectangle of the picture as the scene looks now: the mean, minimum, maximum, median (p50) and 99th percentile (p99) of its brightness (luma) or of one colour, as encoded (srgb) or as light (linear).", Role::Observer,
                paramsWith({{"rect", rectSchema()}, {"stat", stats}, {"channel", {{"enum", {"luma", "r", "g", "b"}}, {"description", "default luma"}}}, {"space", {{"enum", {"linear", "srgb"}}, {"description", "default linear"}}}}, {"rect"}),
                Json::parse(R"json({"type":"object","required":["rect","channel","space","count","frame"],"properties":{"rect":{"type":"object"},"channel":{"type":"string"},"space":{"type":"string"},"count":{"type":"integer"},"mean":{"type":"number"},"min":{"type":"number"},"max":{"type":"number"},"p50":{"type":"number"},"p99":{"type":"number"},"frame":{"type":"string","format":"uint64"}}})json"),
                Json::parse(R"json([{"params":{"rect":{"x":0,"y":0,"width":100,"height":50},"stat":["mean","max"]},"result":{"rect":{"x":0,"y":0,"width":100,"height":50},"channel":"luma","space":"linear","count":5000,"mean":0.18,"max":0.9,"frame":"120"}}])json"),
                {ErrorCode::Unsupported, ErrorCode::BadParams},
                [&session, &frames](const Request& request, CallContext&) {
                    const Image image = captured(frames, request.params);
                    const Rect rect = checkedRect(image, request.params["rect"], "the rect");
                    const std::string channel = request.params.value("channel", std::string("luma"));
                    const std::string space = request.params.value("space", std::string("linear"));
                    const RegionStats measured = measureRegion(image, rect, channelOf(channel), space == "srgb" ? Space::Srgb : Space::Linear);
                    const std::vector<std::string> wanted = request.params.contains("stat") ? request.params["stat"].get<std::vector<std::string>>() : std::vector<std::string>{"mean", "min", "max", "p50", "p99"};
                    HandlerResult result;
                    result.result = {{"rect", rectJson(rect)}, {"channel", channel}, {"space", space}, {"count", measured.count}, {"frame", uint64Text(session.frame())}};
                    for (const std::string& name : wanted) {
                        result.result[name] = name == "mean" ? measured.mean : name == "min" ? measured.minimum : name == "max" ? measured.maximum : name == "p50" ? measured.p50 : measured.p99;
                    }
                    return result;
                }));
        }

        void addMeasureFrame(MethodTable& table, SessionHost& session, FrameHost& frames)
        {
            table.addCore(makeMethod("measure.frame", "The engine's own numbers about its last frame: times, draw calls, triangles, entities and memory, as the engine reports them.", Role::Observer, Json::parse(R"json({"type":"object","additionalProperties":false})json"),
                                     Json::parse(R"json({"type":"object","required":["frame","stats"],"properties":{"frame":{"type":"string","format":"uint64"},"stats":{"type":"object"}}})json"),
                                     Json::parse(R"json([{"params":{},"result":{"frame":"120","stats":{"drawCalls":42}}}])json"), {},
                                     [&session, &frames](const Request&, CallContext&) {
                                         HandlerResult result;
                                         result.result = {{"frame", uint64Text(session.frame())}, {"stats", frames.frameStats()}};
                                         return result;
                                     }));
        }

    } // namespace

    void registerCaptureMethods(MethodTable& table, SessionHost& session, FrameHost& frames)
    {
        addCaptureFrame(table, session, frames);
        addMeasurePixel(table, session, frames);
        addMeasureRegion(table, session, frames);
        addMeasureFrame(table, session, frames);
    }

} // Zoom
