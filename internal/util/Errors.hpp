#pragma once

#include <exception>
#include <string>

// How failures leave the library. Exceptions are used inside Lens but never cross the library boundary (they are not
// safe between modules built by different compilers). Every function of a public interface runs its body through
// guarded()/guardedVoid(), which turns an exception into a return value plus a message for Lens::lastError().

namespace Lens::Internal {

    // Remembers the message for Lens::lastError() (per thread).
    void setLastError(const std::string& message);

    template<typename Result, typename Body>
    Result guarded(Result fallback, Body&& body) noexcept
    {
        try {
            return body();
        } catch (const std::exception& error) {
            setLastError(error.what());
        } catch (...) {
            setLastError("unknown error");
        }
        return fallback;
    }

    template<typename Body>
    void guardedVoid(Body&& body) noexcept
    {
        try {
            body();
        } catch (const std::exception& error) {
            setLastError(error.what());
        } catch (...) {
            setLastError("unknown error");
        }
    }

} // Lens::Internal
