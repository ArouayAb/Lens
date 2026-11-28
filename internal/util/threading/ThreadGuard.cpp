#include "util/threading/ThreadGuard.hpp"

#include <cstdio>
#include <cstdlib>
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    void ThreadGuard::wrongThread(const char* what)
    {
        LENS_LOG(error, "{} was called from a thread other than the one that created the engine", what);
        std::fprintf(stderr, "Lens: %s was called from a thread other than the one that created the engine (see docs/threading.md)\n", what);
        std::abort();
    }

} // Lens::Internal
