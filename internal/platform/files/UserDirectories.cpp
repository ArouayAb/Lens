#include "platform/files/UserDirectories.hpp"

#include <cctype>
#include <cstdlib>

namespace Lens::Internal {

    std::filesystem::path userSettingsDirectory()
    {
        namespace fs = std::filesystem;
        const auto fromEnvironment = [](const char* name) {
            const char* value = std::getenv(name);
            return value != nullptr ? fs::path(value) : fs::path();
        };

        fs::path folder;
#if defined(_WIN32)
        folder = fromEnvironment("APPDATA") / "Lens";
#elif defined(__APPLE__)
        folder = fromEnvironment("HOME") / "Library" / "Application Support" / "Lens";
#else
        const fs::path config = fromEnvironment("XDG_CONFIG_HOME");
        folder = !config.empty() ? config / "lens" : fromEnvironment("HOME") / ".config" / "lens";
#endif
        std::error_code error;
        fs::create_directories(folder, error); // if this fails, saving reports it; loading just finds no file
        return folder;
    }

    std::string settingsFileNameFor(const std::string& title)
    {
        std::string name;
        for (const char c : title) {
            const auto byte = static_cast<unsigned char>(c);
            if (std::isalnum(byte) != 0) name += static_cast<char>(std::tolower(byte));
            else if (!name.empty() && name.back() != '_') name += '_'; // runs of other characters become one '_', and none at the start
        }
        while (!name.empty() && name.back() == '_') name.pop_back();
        if (name.empty()) name = "lens";
        name += "_settings.json";
        return name;
    }

} // Lens::Internal
