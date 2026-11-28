#pragma once

#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/session/Session.hpp"
#include "zoom/server/session/SessionHost.hpp"

namespace Zoom {

    // Registers the methods of the `session` family: state, run, pause, step, setSeed, setClock, hash and quit. A step does not answer in its own call: it holds the connection's request (`deferred`) and the
    // Inspector answers it when the frames are done. The session and the host must outlive the table's use.
    void registerSessionMethods(MethodTable& table, Session& session, SessionHost& host);

} // Zoom
