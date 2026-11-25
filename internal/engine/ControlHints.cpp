#include "engine/ControlHints.hpp"
#include "util/Log.hpp"

namespace Lens::Internal {

    std::string formatControl(const ControlHintEntry& entry)
    {
        LENS_LOG_BEGIN(debug, "formatControl", entry);
        LENS_RETURN(debug, "formatControl", "[" + entry.keys + "] " + entry.description);
    }

    std::string controlsTitleSuffix(const std::vector<ControlHintEntry>& entries)
    {
        LENS_LOG_BEGIN(debug, "controlsTitleSuffix", entries);
        if (entries.empty()) {
            LENS_RETURN(debug, "controlsTitleSuffix", std::string{});
        }
        std::string suffix = "  |";
        for (const ControlHintEntry& entry : entries) {
            suffix += "  " + formatControl(entry);
        }
        { LENS_LOG_END(debug, "controlsTitleSuffix", suffix); return suffix; }
    }

    std::vector<std::string> controlsLines(const std::vector<ControlHintEntry>& entries, size_t maxCharacters)
    {
        LENS_LOG_BEGIN(debug, "controlsLines", entries, maxCharacters);
        std::vector<std::string> lines;
        std::string line;
        for (const ControlHintEntry& entry : entries) {
            const std::string text = formatControl(entry);
            if (!line.empty() && line.size() + 2 + text.size() > maxCharacters) {
                lines.push_back(std::move(line));
                line.clear();
            }
            line += (line.empty() ? "" : "  ") + text;
        }
        if (!line.empty()) {
            lines.push_back(std::move(line));
        }
        { LENS_LOG_END(debug, "controlsLines", lines); return lines; }
    }

} // Lens::Internal
