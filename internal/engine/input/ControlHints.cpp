#include "engine/input/ControlHints.hpp"

namespace Lens::Internal {

    std::string formatControl(const ControlHintEntry& entry)
    {
        return "[" + entry.keys + "] " + entry.description;
    }

    std::string controlsTitleSuffix(const std::vector<ControlHintEntry>& entries)
    {
        if (entries.empty()) {
            return std::string{};
        }
        std::string suffix = "  |";
        for (const ControlHintEntry& entry : entries) {
            suffix += "  " + formatControl(entry);
        }
        return suffix;
    }

    std::vector<std::string> controlsLines(const std::vector<ControlHintEntry>& entries, size_t maxCharacters)
    {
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
        return lines;
    }

} // Lens::Internal
