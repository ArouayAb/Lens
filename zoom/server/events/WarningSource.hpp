#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>

namespace Zoom {

    // Where a connection gets the `warnings` of its answers: the warnings and errors of the engine's log since that connection's last answer. The engine side keeps the place each connection has got to. It is
    // called from the two threads of a connection (the one that reads the socket answers `hello` and `describe`), so it must be safe to call from both.
    class WarningSource {
    public:
        virtual ~WarningSource() = default;
        // The warnings since the last call for this connection (the first call only marks the place: there are none before the client came). A JSON array, empty when there is nothing.
        [[nodiscard]] virtual nlohmann::json take(uint64_t connection) = 0;
        // The connection is gone.
        virtual void forget(uint64_t connection) = 0;
    };

} // Zoom
