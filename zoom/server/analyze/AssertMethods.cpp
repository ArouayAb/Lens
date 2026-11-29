#include "zoom/server/analyze/AnalyzeMethods.hpp"

#include <algorithm>
#include "zoom/server/analyze/AnalyzeParams.hpp"
#include "zoom/server/analyze/ImageCompare.hpp"
#include "zoom/server/analyze/Thumbnails.hpp"
#include "zoom/server/capture/CaptureParams.hpp"
#include "zoom/server/capture/Statistics.hpp"
#include "zoom/server/protocol/Framing.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // How much of a heatmap travels inside the error: a bigger picture is described without it (the numbers still say how bad it is).
        constexpr size_t maxHeatmapBytes = 2u * 1024u * 1024u;
        constexpr uint32_t channelLevels = 255;
        constexpr const char* assertionEvent = "assertion";

        // A failed assertion: it is told as an event to whoever listens, and is the error of the call (with `data` for the details).
        [[noreturn]] void fail(const EventSink& events, SessionHost& session, const char* method, const std::string& message, Json data)
        {
            if (events) {
                Json event = data;
                event["method"] = method;
                event["message"] = message;
                event["frame"] = uint64Text(session.frame());
                events(assertionEvent, std::move(event));
            }
            throw MethodError(ErrorCode::AssertionFailed, message, std::move(data));
        }

        std::string number(double value)
        {
            char text[32];
            std::snprintf(text, sizeof text, "%.4g", value);
            return text;
        }

        // --- assert.stable ---

        void addStable(MethodTable& table, SessionHost& session, ThumbnailHost& host, const EventSink& events)
        {
            const Json cell = {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}};
            const Json extent = {{"type", "integer"}, {"minimum", 1}, {"maximum", 256}};
            const Json region = {{"type", "object"}, {"required", {"x", "y", "width", "height"}}, {"additionalProperties", false}, {"properties", {{"x", cell}, {"y", cell}, {"width", extent}, {"height", extent}}}, {"description", "a rectangle of cells of the thumbnail (default: all of it)"}};
            const Json params = {{"type", "object"}, {"required", {"maxDelta"}}, {"additionalProperties", false},
                                 {"properties", {{"from", frameSchema("the first frame (default: the oldest remembered)")}, {"to", frameSchema("the last frame (default: the newest)")}, {"region", region},
                                                 {"maxDelta", {{"type", "number"}, {"minimum", 0}, {"maximum", 1}, {"description", "the most the region's mean brightness (0 to 1) may change from one frame to the next"}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["stable","maxChange","frame","changesLooked","from","to"],"properties":{"stable":{"type":"boolean"},"maxChange":{"type":"number"},"frame":{"type":"string"},"changesLooked":{"type":"integer"},"from":{"type":"string"},"to":{"type":"string"}}})");
            table.addCore(makeMethod("assert.stable", "Asserts that a region of the picture stays quiet: its mean brightness never changes by more than maxDelta from one frame to the next over the frames. Fails with the biggest change and its frame. Works on the thumbnails.", Role::Observer, params, result,
                                     Json::array({{{"params", {{"from", "100"}, {"to", "160"}, {"maxDelta", 0.02}}}, {"result", {{"stable", true}, {"maxChange", 0.004}, {"frame", "117"}, {"changesLooked", 60}, {"from", "100"}, {"to", "160"}}}}}), {ErrorCode::Unsupported, ErrorCode::BadParams, ErrorCode::AssertionFailed},
                                     [&host, &session, events](const Request& request, CallContext&) {
                                         const ThumbnailInfo info = availableThumbnails(host);
                                         const Range range = rangeOf(request.params, info);
                                         CellRect where{0, 0, info.columns, info.rows};
                                         if (request.params.contains("region")) {
                                             const Json& value = request.params["region"];
                                             where = {value["x"].get<uint32_t>(), value["y"].get<uint32_t>(), value["width"].get<uint32_t>(), value["height"].get<uint32_t>()};
                                         }
                                         if (where.x + where.width > info.columns || where.y + where.height > info.rows) throw MethodError(ErrorCode::BadParams, "the region is not inside the thumbnail's grid of " + std::to_string(info.columns) + " by " + std::to_string(info.rows) + " cells");
                                         const double maxDelta = request.params["maxDelta"].get<double>();
                                         const StableResult stable = analyzeStable(host.fetch(range.from, range.to), where, maxDelta);
                                         Json out = {{"stable", stable.stable}, {"maxChange", stable.maxChange}, {"frame", uint64Text(stable.frame)}, {"changesLooked", stable.changesLooked}, {"from", uint64Text(range.from)}, {"to", uint64Text(range.to)}, {"maxDelta", maxDelta}};
                                         if (!stable.stable) fail(events, session, "assert.stable", "the region changed by " + number(stable.maxChange) + " in frame " + std::to_string(stable.frame) + ", more than the " + number(maxDelta) + " allowed: analyze.temporal says which cells", std::move(out));
                                         return HandlerResult{std::move(out), {}, false};
                                     }));
        }

        // --- assert.image and assert.record ---

        Json heatmapJson(FrameHost& frames, const Image& heatmap)
        {
            if (heatmap.rgba.empty()) return nullptr;
            const std::vector<uint8_t> png = frames.encodePng(heatmap);
            if (png.size() > maxHeatmapBytes) return {{"omitted", "the heatmap is bigger than " + std::to_string(maxHeatmapBytes) + " bytes: ask for a smaller picture with width and height"}};
            return {{"mime", "image/png"}, {"encoding", "base64"}, {"size", png.size()}, {"data", base64Encode(png)}};
        }

        Tolerance toleranceOf(const Json& params)
        {
            Tolerance tolerance;
            if (params.contains("tolerance")) {
                tolerance.channel = params["tolerance"].value("channel", 0u);
                tolerance.pixels = params["tolerance"].value("pixels", static_cast<size_t>(0));
            }
            return tolerance;
        }

        const Json& goldenSchemaName()
        {
            static const Json schema = {{"type", "string"}, {"minLength", 1}, {"maxLength", maxGoldenNameLength}, {"description", "the name of the golden picture: letters, digits, - _ and . (starting with a letter or digit), kept in the engine's folder of goldens"}};
            return schema;
        }

        std::string goldenName(const Json& params)
        {
            const std::string name = params["golden"].get<std::string>();
            if (!isGoldenName(name)) throw MethodError(ErrorCode::BadParams, "the golden's name must be letters, digits, - _ and . (starting with a letter or digit, at most " + std::to_string(maxGoldenNameLength) + " characters)");
            return name;
        }

        void addImage(MethodTable& table, SessionHost& session, FrameHost& frames, const EventSink& events)
        {
            const Json tolerance = {{"type", "object"}, {"additionalProperties", false},
                                    {"properties", {{"channel", {{"type", "integer"}, {"minimum", 0}, {"maximum", channelLevels}, {"description", "how far one channel (0 to 255) may be from the golden's before the pixel differs (default 0)"}}},
                                                    {"pixels", {{"type", "integer"}, {"minimum", 0}, {"description", "how many pixels may differ before the picture does (default 0)"}}}}},
                                    {"description", "how much the pictures may differ"}};
            const Json params = paramsWith({{"golden", goldenSchemaName()}, {"tolerance", tolerance}, {"heatmap", {{"type", "boolean"}, {"description", "on failure, return a picture of where it differs (default true)"}}}}, {"golden"});
            const Json result = Json::parse(R"({"type":"object","required":["same","golden","width","height","differing","maxDelta","frame"],"properties":{"same":{"type":"boolean"},"golden":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"},"differing":{"type":"integer"},"maxDelta":{"type":"integer"},"frame":{"type":"string"}}})");
            table.addCore(makeMethod("assert.image", "Asserts that the scene as it looks now is the same picture as a stored golden one (assert.record makes one): it is drawn at the golden's size and compared pixel by pixel, within the tolerance. Fails, with a heatmap of "
                                     "where it differs inside the error, when more pixels differ than allowed. A render of the scene, not the window's own pixels.",
                                     Role::Observer, params, result,
                                     Json::array({{{"params", {{"golden", "lights-on"}, {"tolerance", {{"channel", 2}, {"pixels", 10}}}}}, {"result", {{"same", true}, {"golden", "lights-on"}, {"width", 640}, {"height", 360}, {"differing", 0}, {"maxDelta", 0}, {"frame", "120"}}}}}),
                                     {ErrorCode::Unsupported, ErrorCode::BadParams, ErrorCode::AssertionFailed},
                                     [&session, &frames, events](const Request& request, CallContext&) {
                                         const std::string name = goldenName(request.params);
                                         std::optional<Image> golden;
                                         try {
                                             golden = frames.loadGolden(name);
                                         } catch (const std::exception& error) {
                                             throw MethodError(ErrorCode::Internal, "the golden " + name + " could not be read: " + error.what());
                                         }
                                         if (!golden) throw MethodError(ErrorCode::BadParams, "there is no golden named " + name + ": assert.record stores the picture as it is now under a name");
                                         Json sized = request.params;
                                         if (!sized.contains("width")) sized["width"] = golden->width;
                                         if (!sized.contains("height")) sized["height"] = golden->height;
                                         const Image actual = captured(frames, sized);
                                         const CompareResult compared = compareImages(actual, *golden, toleranceOf(request.params), request.params.value("heatmap", true));
                                         Json out = {{"same", compared.same}, {"golden", name}, {"width", golden->width}, {"height", golden->height}, {"differing", compared.differing}, {"pixels", compared.pixelCount}, {"maxDelta", compared.maxDelta}, {"frame", uint64Text(session.frame())}};
                                         if (!compared.sizeMatches) {
                                             out["actual"] = {{"width", actual.width}, {"height", actual.height}};
                                             fail(events, session, "assert.image", "the picture is " + std::to_string(actual.width) + " by " + std::to_string(actual.height) + " but the golden " + name + " is " + std::to_string(golden->width) + " by " + std::to_string(golden->height), std::move(out));
                                         }
                                         if (!compared.same) {
                                             out["heatmap"] = heatmapJson(frames, compared.heatmap);
                                             fail(events, session, "assert.image", std::to_string(compared.differing) + " of " + std::to_string(compared.pixelCount) + " pixels differ from the golden " + name + " (the largest difference of a channel is " + std::to_string(compared.maxDelta) + ")", std::move(out));
                                         }
                                         return HandlerResult{std::move(out), {}, false};
                                     }));
        }

        void addRecord(MethodTable& table, SessionHost& session, FrameHost& frames)
        {
            const Json params = paramsWith({{"golden", goldenSchemaName()}}, {"golden"});
            const Json result = Json::parse(R"({"type":"object","required":["golden","width","height","frame"],"properties":{"golden":{"type":"string"},"width":{"type":"integer"},"height":{"type":"integer"},"frame":{"type":"string"}}})");
            table.addCore(makeMethod("assert.record", "Stores the scene as it looks now as the golden picture of that name (replacing the one that was there), for assert.image to compare with later. It is a render of the scene, at the size given or the window's.", Role::Controller, params, result,
                                     Json::array({{{"params", {{"golden", "lights-on"}, {"width", 640}, {"height", 360}}}, {"result", {{"golden", "lights-on"}, {"width", 640}, {"height", 360}, {"frame", "120"}}}}}), {ErrorCode::Unsupported, ErrorCode::BadParams},
                                     [&session, &frames](const Request& request, CallContext&) {
                                         const std::string name = goldenName(request.params);
                                         const Image image = captured(frames, request.params);
                                         try {
                                             frames.saveGolden(name, image);
                                         } catch (const std::exception& error) {
                                             throw MethodError(ErrorCode::Internal, "the golden " + name + " could not be stored: " + error.what());
                                         }
                                         return HandlerResult{{{"golden", name}, {"width", image.width}, {"height", image.height}, {"frame", uint64Text(session.frame())}}, {}, false};
                                     }));
        }

        // --- assert.measure ---

        void addMeasure(MethodTable& table, SessionHost& session, FrameHost& frames, const EventSink& events)
        {
            const Json params = paramsWith({{"rect", rectSchema()}, {"stat", {{"enum", {"mean", "min", "max", "p50", "p99"}}, {"description", "default mean"}}}, {"channel", {{"enum", {"luma", "r", "g", "b"}}, {"description", "default luma"}}},
                                            {"space", {{"enum", {"linear", "srgb"}}, {"description", "default linear"}}}, {"min", {{"type", "number"}, {"description", "the number may not be below this"}}}, {"max", {{"type", "number"}, {"description", "the number may not be above this"}}}},
                                           {"rect"});
            const Json result = Json::parse(R"({"type":"object","required":["value","frame"],"properties":{"value":{"type":"number"},"frame":{"type":"string"}}})");
            table.addCore(makeMethod("assert.measure", "Asserts that a number measured on the scene as it looks now (the mean, minimum, maximum, median or 99th percentile of the brightness or of one colour in a rectangle) is not below `min` and not above `max` (give one or both). "
                                     "Fails, saying the number, when it is outside.",
                                     Role::Observer, params, result,
                                     Json::array({{{"params", {{"rect", {{"x", 0}, {"y", 0}, {"width", 32}, {"height", 16}}}, {"stat", "mean"}, {"min", 0.0}, {"max", 0.5}}}, {"result", {{"value", 0.2}, {"frame", "120"}}}}}), {ErrorCode::Unsupported, ErrorCode::BadParams, ErrorCode::AssertionFailed},
                                     [&session, &frames, events](const Request& request, CallContext&) {
                                         const bool hasMin = request.params.contains("min");
                                         const bool hasMax = request.params.contains("max");
                                         if (!hasMin && !hasMax) throw MethodError(ErrorCode::BadParams, "give min, max or both: there is nothing to check without a bound");
                                         if (hasMin && hasMax && request.params["min"].get<double>() > request.params["max"].get<double>()) throw MethodError(ErrorCode::BadParams, "min is above max: nothing can be inside");
                                         const Image image = captured(frames, request.params);
                                         const Rect rect = checkedRect(image, request.params["rect"], "the rect");
                                         const std::string channel = request.params.value("channel", std::string("luma"));
                                         const std::string space = request.params.value("space", std::string("linear"));
                                         const std::string stat = request.params.value("stat", std::string("mean"));
                                         const double value = statisticOf(measureRegion(image, rect, channelOf(channel), space == "srgb" ? Space::Srgb : Space::Linear), stat);
                                         Json out = {{"value", value}, {"stat", stat}, {"channel", channel}, {"space", space}, {"rect", rectJson(rect)}, {"frame", uint64Text(session.frame())}};
                                         if (hasMin) out["min"] = request.params["min"];
                                         if (hasMax) out["max"] = request.params["max"];
                                         const bool below = hasMin && value < request.params["min"].get<double>();
                                         const bool above = hasMax && value > request.params["max"].get<double>();
                                         if (below || above) fail(events, session, "assert.measure", "the " + stat + " of the " + channel + " (" + space + ") is " + number(value) + ", " + (below ? "below the minimum " + number(request.params["min"].get<double>()) : "above the maximum " + number(request.params["max"].get<double>())), std::move(out));
                                         return HandlerResult{std::move(out), {}, false};
                                     }));
        }

    } // namespace

    void registerAssertMethods(MethodTable& table, SessionHost& session, ThumbnailHost* thumbnails, FrameHost* frames, EventSink events)
    {
        if (thumbnails != nullptr) addStable(table, session, *thumbnails, events);
        if (frames != nullptr) {
            addImage(table, session, *frames, events);
            addRecord(table, session, *frames);
            addMeasure(table, session, *frames, events);
        }
    }

} // Zoom
