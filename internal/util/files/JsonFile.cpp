#include "util/files/JsonFile.hpp"

#include <fstream>
#include <stdexcept>

namespace Lens::Internal {

    nlohmann::json readJsonFile(const std::filesystem::path& path, const std::function<void(const std::string& problem)>& fail)
    {
        std::ifstream file(path);
        if (!file) fail("cannot be opened");
        nlohmann::json root;
        try {
            root = nlohmann::json::parse(file, nullptr, true, /*ignore_comments=*/true);
        } catch (const nlohmann::json::parse_error& error) {
            fail(std::string("is not valid JSON (") + error.what() + ")");
        }
        if (!root.is_object()) fail("must contain a JSON object");
        return root;
    }

} // namespace Lens::Internal
