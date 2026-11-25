#pragma once

// Paths and small helpers every kind of test needs. The folder of the engine's resources (models, scenes) comes from CMake.

#include <filesystem>
#include <fstream>
#include <string>

#ifndef LENS_RESOURCE_DIR
#error "LENS_RESOURCE_DIR must be defined by the build (see tests/CMakeLists.txt)"
#endif

namespace LensTest {

    inline const char* const sampleModel = LENS_RESOURCE_DIR "/models/sample.gltf";
    inline const char* const demoScene = LENS_RESOURCE_DIR "/scenes/demo.json";
    inline const char* const checkerImage = LENS_RESOURCE_DIR "/models/checker.png";

    // Writes a text file into the temporary folder and returns its path. The caller removes it.
    inline std::filesystem::path writeTempFile(const std::string& name, const std::string& content)
    {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << content;
        return path;
    }

} // namespace LensTest
