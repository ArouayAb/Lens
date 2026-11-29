#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include "zoom/server/analyze/ThumbnailHost.hpp"

namespace Zoom {

    // What the analyze and assert methods share about reading their params and telling a failure.

    // Frames travel as text (they can be larger than a client's numbers): the number in params[key], or none when the key is missing.
    [[nodiscard]] std::optional<uint64_t> frameParam(const nlohmann::json& params, const char* key);
    [[nodiscard]] nlohmann::json frameSchema(const char* what);
    // The grid or region a call names, with the thumbnail's own size as the limit: throws MethodError `bad_params` saying the size when it does not fit.
    [[nodiscard]] GridSize gridParam(const nlohmann::json& params, const ThumbnailInfo& info);
    [[nodiscard]] nlohmann::json gridSchema(const char* what);

    // The thumbnails of the range a call asks for (default: all that are remembered). Throws MethodError `unsupported` (saying why or what to do) when there are none to look at.
    struct Range {
        uint64_t from{0};
        uint64_t to{0};
    };
    [[nodiscard]] ThumbnailInfo availableThumbnails(const ThumbnailHost& host);
    [[nodiscard]] Range rangeOf(const nlohmann::json& params, const ThumbnailInfo& info);

} // Zoom
