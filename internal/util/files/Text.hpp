#pragma once

#include <string>

namespace Lens::Internal {

    // The public interface takes texts as `const char*`, and null means "none": the empty text.
    [[nodiscard]] inline std::string textOf(const char* text)
    {
        return text != nullptr ? text : "";
    }

} // Lens::Internal
