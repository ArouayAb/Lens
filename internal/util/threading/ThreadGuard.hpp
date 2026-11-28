#pragma once

#include <thread>

namespace Lens::Internal {

    // The rule of the engine: every call into it comes from the thread that created it (see docs/threading.md). A guard remembers the thread that made it
    // and checks, at the entry points that change something, that the call comes from there. In Debug builds a call from another thread ends the program
    // with a message that says which call; in release builds the check does nothing.
    class ThreadGuard {
    public:
        // The thread that makes the guard is the one that owns it.
        ThreadGuard() : owner_(std::this_thread::get_id()) {}

        [[nodiscard]] bool isOwner() const { return std::this_thread::get_id() == owner_; }

        // `what` names the call ("Scene::createEntity"), for the message.
        void check(const char* what) const
        {
#if !defined(NDEBUG)
            if (!isOwner()) wrongThread(what);
#else
            static_cast<void>(what);
#endif
        }

    private:
        [[noreturn]] static void wrongThread(const char* what);

        std::thread::id owner_;
    };

} // Lens::Internal
