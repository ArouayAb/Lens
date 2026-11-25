# End-to-end tests: the programs that are built, run the way a user would run them, and judged by what they print, write and return.
# Like the other layers they are doctest cases (one executable, `lens_e2e_tests`, every case a CTest test with the label `e2e`); the programs
# are started by tests/support/Process.hpp, so nothing here needs a shell or Python. The programs they start are defined after this folder is
# read (that is fine: the targets are only looked up when the build files are written).

# Where the programs are, and the files the tests need.
set(LENS_E2E_PROGRAMS lens_collector lens_hello lens_inspect lens_offscreen lens_demo lens_textures)
set(LENS_E2E_DEFINES
    LENS_COLLECTOR_EXE="$<TARGET_FILE:lens_collector>"
    LENS_HELLO_EXE="$<TARGET_FILE:lens_hello>"
    LENS_INSPECT_EXE="$<TARGET_FILE:lens_inspect>"
    LENS_OFFSCREEN_EXE="$<TARGET_FILE:lens_offscreen>"
    LENS_DEMO_EXE="$<TARGET_FILE:lens_demo>"
    LENS_TEXTURES_EXE="$<TARGET_FILE:lens_textures>"
    LENS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")

# The installed package is built and used by another project (InstallAndUse.test.cpp). The installed library does not carry the Vulkan loader
# with it yet (see docs/roadmap.md, phase 10), so the program that uses it is told where the loader is, the way a user's machine has it installed.
find_package(Vulkan QUIET)
get_filename_component(LENS_VULKAN_LOADER_DIR "${Vulkan_LIBRARY}" DIRECTORY)
list(APPEND LENS_E2E_DEFINES
    LENS_CMAKE_COMMAND="${CMAKE_COMMAND}"
    LENS_BUILD_DIR="${CMAKE_BINARY_DIR}"
    LENS_CONSUMER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/consumer"
    LENS_VULKAN_LOADER_DIR="${LENS_VULKAN_LOADER_DIR}")

# lens_internal is only used to read and write picture files (platform/ImageIO.hpp); the programs themselves are black boxes.
lens_add_test_suite(lens_e2e_tests e2e ROOT ${CMAKE_CURRENT_SOURCE_DIR} EXCLUDE window LIBS lens_internal INCLUDES ${CMAKE_CURRENT_SOURCE_DIR} DEFINES ${LENS_E2E_DEFINES})
add_dependencies(lens_e2e_tests ${LENS_E2E_PROGRAMS} lens)

# The library's exports are a check on the file itself, not on a program run, so it stays a CMake script.
add_test(NAME "e2e: the library exports only the public entry points"
    COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:lens> -P ${CMAKE_SOURCE_DIR}/cmake/CheckExports.cmake)
set_tests_properties("e2e: the library exports only the public entry points" PROPERTIES LABELS e2e ENVIRONMENT "LENS_LOG=off")

# Programs that open a window and use the GPU: they run themselves with scripted keys and fail on any validation message. They briefly fill
# the screen (the window modes), so they are only built when asked for: cmake -DLENS_E2E_WINDOWS=ON  (mise run test:window)
option(LENS_E2E_WINDOWS "Also build the end-to-end tests that open windows (they need a display and a GPU, and flash the screen)" OFF)
if(LENS_E2E_WINDOWS)
    lens_add_test_suite(lens_e2e_window_tests "e2e window" ROOT ${CMAKE_CURRENT_SOURCE_DIR}/window LABEL window LIBS lens_internal INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}
        DEFINES ${LENS_E2E_DEFINES})
    add_dependencies(lens_e2e_window_tests ${LENS_E2E_PROGRAMS})
endif()
