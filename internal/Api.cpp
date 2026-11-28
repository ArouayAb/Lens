#include <lens/Api.hpp>

#include <string>
#include "util/diagnostics/Errors.hpp"

namespace Lens {

    namespace {
        thread_local std::string lastErrorMessage;

// The version is written once, as the three numbers in include/lens/Api.hpp (which CMakeLists.txt reads too).
#define LENS_STRINGIFY_(x) #x
#define LENS_STRINGIFY(x) LENS_STRINGIFY_(x)
        constexpr const char* versionText = LENS_STRINGIFY(LENS_VERSION_MAJOR) "." LENS_STRINGIFY(LENS_VERSION_MINOR) "." LENS_STRINGIFY(LENS_VERSION_PATCH);
#undef LENS_STRINGIFY
#undef LENS_STRINGIFY_
    }

    const char* version()
    {
        return versionText;
    }

    const char* lastError()
    {
        return lastErrorMessage.c_str();
    }

    namespace Internal {

        void setLastError(const std::string& message)
        {
            lastErrorMessage = message;
        }

    } // namespace Internal

} // Lens
