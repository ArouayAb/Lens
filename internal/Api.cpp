#include <lens/Api.hpp>
#include "util/Log.hpp"

#include <string>
#include "util/Errors.hpp"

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
        LENS_LOG_BEGIN(debug, "version");
        LENS_RETURN(debug, "version", versionText);
    }

    const char* lastError()
    {
        LENS_LOG_BEGIN(debug, "lastError");
        LENS_RETURN(debug, "lastError", lastErrorMessage.c_str());
    }

    namespace Internal {

        void setLastError(const std::string& message)
        {
            LENS_LOG_BEGIN(debug, "setLastError", message);
            lastErrorMessage = message;
            LENS_LOG_END(debug, "setLastError");
        }

    } // namespace Internal

} // Lens
