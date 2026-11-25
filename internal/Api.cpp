#include <lens/Api.hpp>

#include <string>
#include "util/Errors.hpp"

namespace Lens {

    namespace {
        thread_local std::string lastErrorMessage;
    }

    const char* version()
    {
        return "0.2.0";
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
