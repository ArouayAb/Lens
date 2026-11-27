#pragma once

#include <filesystem>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>

namespace Lens::Internal {

    // Reads a JSON file whose top level is an object. Comments (`//` and `/* */`) are allowed, because these are files that people write.
    // What can go wrong is told to `fail` as the end of a sentence about the file ("cannot be opened", "is not valid JSON (...)", "must contain a
    // JSON object"); `fail` makes the whole message (it starts with what kind of file this is and its name) and throws it.
    [[nodiscard]] nlohmann::json readJsonFile(const std::filesystem::path& path, const std::function<void(const std::string& problem)>& fail);

} // namespace Lens::Internal
