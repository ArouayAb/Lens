#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/capture/Statistics.hpp"

namespace Zoom {

    // What the methods that look at a picture of the scene share: how a call says what to draw and where to look, and how that is checked.

    // How big a picture may be asked for (the schema of the width and height of a call).
    inline constexpr uint32_t smallestPictureSide = 16;
    inline constexpr uint32_t largestPictureSide = 4096;

    // How many statistics a list may name: mean, min, max, p50, p99 (a list of more is a mistake).
    inline constexpr uint32_t statisticCount = 5;

    [[nodiscard]] nlohmann::json rectSchema();
    // The params of a method that draws: the size of the picture (all coordinates in the method are in that picture), and what the method adds.
    [[nodiscard]] nlohmann::json paramsWith(const nlohmann::json& extra, const std::vector<std::string>& required = {});
    [[nodiscard]] Rect rectOf(const nlohmann::json& value);
    [[nodiscard]] nlohmann::json rectJson(const Rect& rect);

    // The size a call draws at: the width and height it gives, or the engine's own size brought down to fit a reasonable box.
    [[nodiscard]] Size pictureSize(const FrameHost& frames, const nlohmann::json& params);
    // The picture the call asks for, drawn now (at the size it gives, or the engine's own brought down to fit a reasonable box). Throws MethodError `unsupported` where the engine cannot draw.
    [[nodiscard]] Image captured(FrameHost& frames, const nlohmann::json& params);
    // The rectangle in the call's value, checked to lie inside the picture (MethodError `bad_params` saying where it is wrong when not).
    [[nodiscard]] Rect checkedRect(const Image& image, const nlohmann::json& value, const char* what);

    [[nodiscard]] Channel channelOf(const std::string& name);
    // The statistic of that name ("mean", "min", "max", "p50" or "p99") of measured values.
    [[nodiscard]] double statisticOf(const RegionStats& stats, const std::string& name);

} // Zoom
