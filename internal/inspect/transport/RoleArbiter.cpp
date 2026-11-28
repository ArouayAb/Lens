#include "inspect/transport/RoleArbiter.hpp"

namespace Lens::Internal::Inspect {

    RoleArbiter::Grant RoleArbiter::request(uint64_t connection, Role wanted, bool orObserver)
    {
        std::lock_guard lock(mutex_);
        if (wanted == Role::Observer) return {true, Role::Observer};
        if (!controller_ || *controller_ == connection) {
            controller_ = connection;
            return {true, Role::Controller};
        }
        if (orObserver) return {true, Role::Observer};
        return {false, Role::Observer};
    }

    void RoleArbiter::release(uint64_t connection)
    {
        std::lock_guard lock(mutex_);
        if (controller_ && *controller_ == connection) controller_.reset();
    }

    std::optional<uint64_t> RoleArbiter::controller() const
    {
        std::lock_guard lock(mutex_);
        return controller_;
    }

} // Lens::Internal::Inspect
