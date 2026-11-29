#pragma once

#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/trace/TraceHost.hpp"
#include "zoom/server/trace/TracePins.hpp"
#include "zoom/server/trace/TraceSubscriptions.hpp"

namespace Zoom {

    // Registers the methods that read what the engine decided, as records of its topics: trace.topics (what can be told), trace.enable (turn topics on or off), trace.query (the records of frames already
    // gone by, with no earlier subscription) and trace.subscribe (the records of every new frame, as events). The topics are the engine's: a new topic needs no new method.
    void registerTraceMethods(MethodTable& table, TraceHost& host, TraceSubscriptions& subscriptions, TracePins& pins);

} // Zoom
