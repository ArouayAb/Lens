#pragma once

// Export macro and library-wide functions.
//
// Lens ships as one shared library (lens.dll, liblens.dylib, liblens.so). Only what is marked LENS_API is
// visible to programs that use it; everything else inside the library is hidden.

#if defined(_WIN32)
#if defined(LENS_BUILDING_LIBRARY)
#define LENS_API __declspec(dllexport)
#elif defined(LENS_STATIC)
#define LENS_API
#else
#define LENS_API __declspec(dllimport)
#endif
#else
#define LENS_API __attribute__((visibility("default")))
#endif

#define LENS_VERSION_MAJOR 0
#define LENS_VERSION_MINOR 2
#define LENS_VERSION_PATCH 0

namespace Lens {

    // "major.minor.patch", from the LENS_VERSION_ macros above
    LENS_API const char* version();

    // The message of the last call on this thread that failed, or "" if none did. Functions that can fail report
    // it by returning false, nullptr or an invalid handle; this says why. The text stays valid until the next call
    // into Lens on the same thread.
    LENS_API const char* lastError();

} // Lens
