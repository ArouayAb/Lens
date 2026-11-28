#pragma once

#include <exception>
#include <source_location>
#include <string>
#include "util/diagnostics/Log.hpp"

// How failures leave the library. Exceptions are used inside Lens but never cross the library boundary (they are not
// safe between modules built by different compilers). Every function of a public interface runs its body through
// guarded()/guardedVoid(), which turns an exception into a return value plus a message for Lens::lastError().

namespace Lens::Internal {

    // Remembers the message for Lens::lastError() (per thread).
    void setLastError(const std::string& message);

    // The error that is caught is logged with the name of the function that was guarded (the caller, through the default argument). Without
    // logging the functions are the plain ones, with no extra parameter.
#if LENS_LOGGING
#define LENS_GUARD_LOCATION_PARAMETER , std::source_location where = std::source_location::current()
#define LENS_GUARD_LOG(message) LENS_LOG(error, "{} failed: {}", where.function_name(), message)
#else
#define LENS_GUARD_LOCATION_PARAMETER
#define LENS_GUARD_LOG(message) ((void)0)
#endif

    template<typename Result, typename Body>
    Result guarded(Result fallback, Body&& body LENS_GUARD_LOCATION_PARAMETER) noexcept
    {
        try {
            return body();
        } catch (const std::exception& error) {
            LENS_GUARD_LOG(error.what());
            setLastError(error.what());
        } catch (...) {
            LENS_GUARD_LOG("unknown error");
            setLastError("unknown error");
        }
        return fallback;
    }

    template<typename Body>
    void guardedVoid(Body&& body LENS_GUARD_LOCATION_PARAMETER) noexcept
    {
        try {
            body();
        } catch (const std::exception& error) {
            LENS_GUARD_LOG(error.what());
            setLastError(error.what());
        } catch (...) {
            LENS_GUARD_LOG("unknown error");
            setLastError("unknown error");
        }
    }

} // Lens::Internal
