#pragma once

#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Zoom {

    // Registers the methods that let a client see the program and measure what it sees: capture.frame (a picture, whole or a part), measure.pixel, measure.region and measure.frame. They need the engine to draw
    // (FrameHost::unsupportedReason says if it cannot, and they then answer `unsupported`). All of them only read.
    void registerCaptureMethods(MethodTable& table, SessionHost& session, FrameHost& frames);

} // Zoom
