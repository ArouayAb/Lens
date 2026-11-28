#pragma once

#include <exception>
#include <utility>

namespace Lens::Internal {

    // Cleanup that runs when a scope ends, so a function does not need `try { ... } catch (...) { undo; throw; }` to undo its work.
    //
    //   const auto release = scopeExit([&] { assets.dropTexture(texture); });   // always, on return and on a throw
    //   const auto rollback = onFailure([&] { state.free(slot); });             // only when an exception leaves the scope
    //
    // The cleanup must not throw: if it does, the error is dropped, so the original exception is the one the caller sees.
    // Keep the guard in a named variable; without a name it is destroyed at once.

    template <typename Cleanup>
    class [[nodiscard]] ScopeExit {
    public:
        explicit ScopeExit(Cleanup cleanup) : cleanup_(std::move(cleanup)) {}
        ScopeExit(const ScopeExit&) = delete;
        ScopeExit& operator=(const ScopeExit&) = delete;
        ~ScopeExit()
        {
            try {
                cleanup_();
            } catch (...) {
            }
        }

    private:
        Cleanup cleanup_;
    };

    template <typename Cleanup>
    class [[nodiscard]] ScopeFailure {
    public:
        explicit ScopeFailure(Cleanup cleanup) : cleanup_(std::move(cleanup)), uncaught_(std::uncaught_exceptions()) {}
        ScopeFailure(const ScopeFailure&) = delete;
        ScopeFailure& operator=(const ScopeFailure&) = delete;
        ~ScopeFailure()
        {
            if (std::uncaught_exceptions() <= uncaught_) return; // the scope ended normally (a guard made while another exception unwinds ignores that one)
            try {
                cleanup_();
            } catch (...) {
            }
        }

    private:
        Cleanup cleanup_;
        int uncaught_;
    };

    template <typename Cleanup>
    [[nodiscard]] ScopeExit<Cleanup> scopeExit(Cleanup cleanup)
    {
        return ScopeExit<Cleanup>(std::move(cleanup));
    }

    template <typename Cleanup>
    [[nodiscard]] ScopeFailure<Cleanup> onFailure(Cleanup cleanup)
    {
        return ScopeFailure<Cleanup>(std::move(cleanup));
    }

} // Lens::Internal
