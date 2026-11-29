#include "zoom/server/capture/CaptureParams.hpp"

#include <algorithm>
#include <stdexcept>
#include "zoom/server/methods/Methods.hpp"
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The box a picture is brought down into when no size is asked (a big window is not drawn at its full size by default: the picture is for looking at).
        constexpr uint32_t defaultBoxWidth = 1920;
        constexpr uint32_t defaultBoxHeight = 1080;

        Json sideSchema(const char* what)
        {
            return {{"type", "integer"}, {"minimum", smallestPictureSide}, {"maximum", largestPictureSide}, {"description", what}};
        }

        // The size to draw at when a call gives none: the engine's own size, brought down (keeping its shape) to fit the default box, and never below the smallest picture.
        Size defaultPicture(Size window)
        {
            if (window.width > defaultBoxWidth || window.height > defaultBoxHeight) {
                const double scale = std::min(static_cast<double>(defaultBoxWidth) / window.width, static_cast<double>(defaultBoxHeight) / window.height);
                window.width = static_cast<uint32_t>(window.width * scale);
                window.height = static_cast<uint32_t>(window.height * scale);
            }
            return {std::max(window.width, smallestPictureSide), std::max(window.height, smallestPictureSide)};
        }

    } // namespace

    nlohmann::json rectSchema()
    {
        const Json coordinate = {{"type", "integer"}, {"minimum", 0}, {"maximum", largestPictureSide}};
        const Json extent = {{"type", "integer"}, {"minimum", 1}, {"maximum", largestPictureSide}};
        return {{"type", "object"}, {"required", {"x", "y", "width", "height"}}, {"additionalProperties", false}, {"properties", {{"x", coordinate}, {"y", coordinate}, {"width", extent}, {"height", extent}}}};
    }

    nlohmann::json paramsWith(const nlohmann::json& extra, const std::vector<std::string>& required)
    {
        Json properties = {{"width", sideSchema("the width of the picture to draw, in pixels; all coordinates are in this picture (default: the window's, brought down to fit 1920 by 1080)")},
                           {"height", sideSchema("the height of the picture to draw, in pixels (default: the window's, brought down to fit 1920 by 1080)")}};
        for (const auto& [key, value] : extra.items()) properties[key] = value;
        Json schema = {{"type", "object"}, {"additionalProperties", false}, {"properties", properties}};
        if (!required.empty()) schema["required"] = required;
        return schema;
    }

    Rect rectOf(const nlohmann::json& value)
    {
        return {value["x"].get<uint32_t>(), value["y"].get<uint32_t>(), value["width"].get<uint32_t>(), value["height"].get<uint32_t>()};
    }

    nlohmann::json rectJson(const Rect& rect) { return {{"x", rect.x}, {"y", rect.y}, {"width", rect.width}, {"height", rect.height}}; }

    Size pictureSize(const FrameHost& frames, const nlohmann::json& params)
    {
        const Size fallback = defaultPicture(frames.defaultSize());
        return {params.contains("width") ? params["width"].get<uint32_t>() : fallback.width, params.contains("height") ? params["height"].get<uint32_t>() : fallback.height};
    }

    Image captured(FrameHost& frames, const nlohmann::json& params)
    {
        if (const std::string why = frames.unsupportedReason(); !why.empty()) throw MethodError(ErrorCode::Unsupported, why);
        const Size size = pictureSize(frames, params);
        const uint32_t width = size.width;
        const uint32_t height = size.height;
        try {
            return frames.capture(width, height);
        } catch (const std::exception& error) {
            throw MethodError(ErrorCode::Internal, std::string("the picture could not be drawn: ") + error.what());
        }
    }

    Rect checkedRect(const Image& image, const nlohmann::json& value, const char* what)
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

    double statisticOf(const RegionStats& stats, const std::string& name)
    {
        return name == "mean" ? stats.mean : name == "min" ? stats.minimum : name == "max" ? stats.maximum : name == "p50" ? stats.p50 : stats.p99;
    }

} // Zoom
