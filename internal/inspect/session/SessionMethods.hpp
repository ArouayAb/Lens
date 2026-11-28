#pragma once

#include "inspect/methods/MethodTable.hpp"
#include "inspect/session/Session.hpp"
#include "inspect/session/SessionHost.hpp"

namespace Lens::Internal::Inspect {

    // Registers the methods of the `session` family: state, run, pause, step, setSeed, setClock, hash and quit. A step does not answer in its own call: it holds the connection's request (`deferred`) and the
    // Inspector answers it when the frames are done. The session and the host must outlive the table's use.
    void registerSessionMethods(MethodTable& table, Session& session, SessionHost& host);

} // Lens::Internal::Inspect
