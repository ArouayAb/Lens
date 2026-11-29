#pragma once

#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include "zoom/server/analyze/ThumbnailHost.hpp"
#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Zoom {

    // Tells the clients an event of this kind (see EventLog): how a failed assertion is told besides being the error of the call.
    using EventSink = std::function<void(const std::string& kind, nlohmann::json data)>;

    // Registers the methods that find what changes from frame to frame, by numbers: analyze.thumbnails (what is remembered), analyze.temporal (where and when the picture jumped) and analyze.diff (two frames, region by
    // region). They only read.
    void registerAnalyzeMethods(MethodTable& table, ThumbnailHost& thumbnails);

    // Registers the assertions, which say yes or no: assert.stable (a region stays quiet over frames; needs `thumbnails`), assert.image (the picture against a stored one, with a heatmap of the difference when it fails) and
    // assert.measure (a number of the picture is within bounds); the last two need `frames`. A failed assertion is an `assertion_failed` error and an `assertion` event. A null host leaves out the methods that need it.
    void registerAssertMethods(MethodTable& table, SessionHost& session, ThumbnailHost* thumbnails, FrameHost* frames, EventSink events);

} // Zoom
