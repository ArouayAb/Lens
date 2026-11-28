#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include "inspect/protocol/Protocol.hpp"

namespace Lens::Internal::Inspect {

    // Who is the controller. One connection at a time may change the state of the engine; any number may observe (decision #155). A connection that goes away gives the place back at once.
    class RoleArbiter {
    public:
        struct Grant {
            bool granted{false};  // false: the role asked for is taken and the client did not accept a downgrade
            Role role{Role::Observer};
        };

        // `wanted` is what the connection asks for. An observer is always granted. The controller place goes to the first to ask; a second who asked with `orObserver` is made an observer, else refused.
        [[nodiscard]] Grant request(uint64_t connection, Role wanted, bool orObserver);

        // A connection leaves: if it was the controller, the place is free.
        void release(uint64_t connection);

        [[nodiscard]] std::optional<uint64_t> controller() const;

    private:
        mutable std::mutex mutex_;
        std::optional<uint64_t> controller_;
    };

} // Lens::Internal::Inspect
