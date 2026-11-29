#pragma once

#include "zoom/server/capture/FrameHost.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/plan/PlanRunner.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Zoom {

    // Registers capture.sheet: a picture of several frames of the run in one image, with the frame numbers on them. It is a plan of the plan runner (step to the next frame, take the picture, and so on), so it is deferred, tells
    // its progress, can be cancelled and leaves the engine paused, at the last frame of the sheet. Needs an engine that draws. For the controller (it steps the engine).
    void registerSheetMethods(MethodTable& table, PlanRunner& runner, FrameHost& frames, SessionHost& host);

} // Zoom
