#include <lens/Api.hpp>
#include "util/Log.hpp"

#include <string>
#include "util/Errors.hpp"

namespace Lens {

    namespace {
        thread_local std::string lastErrorMessage;
    }

    const char* version()
    {
        LENS_LOG_BEGIN(debug, "version");
        { LENS_LOG_END(debug, "version", "0.2.0"); return "0.2.0"; }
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
