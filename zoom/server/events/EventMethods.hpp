#pragma once

#include "zoom/server/events/EventLog.hpp"
#include "zoom/server/methods/MethodTable.hpp"

namespace Zoom {

    // Registers the methods that read what the engine said: events.read (the events after a cursor: state changes, hitches, progress, the warnings and errors of the log) and engine.log (the recent lines of the
    // log, from a ring). Both only read. The events are also pushed to the clients that are connected (see Inspector); this is how a client that was not, or that reconnects, catches up.
    void registerEventMethods(MethodTable& table, const EventLog& log);

} // Zoom
