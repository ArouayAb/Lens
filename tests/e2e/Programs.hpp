#pragma once

// Where the built programs are, and the small things every end-to-end test does with them. The paths come from CMake (tests/e2e/CMakeLists.txt).

#include <filesystem>
#include <string>
#include <vector>
#include "process/Process.hpp"

namespace LensTest::Programs {

    inline const std::filesystem::path collector = LENS_COLLECTOR_EXE;
    inline const std::filesystem::path inspect = LENS_INSPECT_EXE;
    inline const std::filesystem::path offscreen = LENS_OFFSCREEN_EXE;
    inline const std::filesystem::path hello = LENS_HELLO_EXE;
    inline const std::filesystem::path demo = LENS_DEMO_EXE;
    inline const std::filesystem::path textures = LENS_TEXTURES_EXE;
    inline const std::filesystem::path stress = LENS_STRESS_EXE;
    inline const std::filesystem::path profileCompare = LENS_PROFILE_COMPARE_EXE;

    // A file name in the temporary folder that no other test uses, with nothing in it.
    [[nodiscard]] inline std::filesystem::path scratchFile(const std::string& name)
    {
        const std::filesystem::path path = std::filesystem::temp_directory_path() / ("lens_e2e_" + name);
        std::filesystem::remove(path);
        return path;
    }

    // What a program that uses the graphics API prints when the machine has none, so that the test can skip instead of fail.
    [[nodiscard]] inline bool looksLikeNoGpu(const std::string& output)
    {
        return matches(output, "vulkan|gpu|device|display", /*ignoreCase=*/true);
    }

    // A message of the validation layer: never acceptable in a program that runs on the GPU.
    [[nodiscard]] inline bool hasValidationMessage(const std::string& output)
    {
        return matches(output, "VUID|Validation Error");
    }

} // namespace LensTest::Programs
