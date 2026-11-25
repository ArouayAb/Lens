# End-to-end tests: the programs that are built, run the way a user would run them, and judged by what they print, write and return.
# Registered with the label `e2e`. They use the examples and Collector, which are defined after this folder is read (that is fine: the
# targets are only looked up when the build files are written).

find_package(Python3 COMPONENTS Interpreter)

# --- Programs that need no window and no GPU -------------------------------------------------------------------------------------------
add_test(NAME "e2e: Collector runs 120 frames headless" COMMAND lens_collector --headless --backend null --frames 120)

add_test(NAME "e2e: lens_inspect lists a scene file" COMMAND lens_inspect ${LENS_RESOURCE_DIR}/scenes/demo.json)
set_tests_properties("e2e: lens_inspect lists a scene file" PROPERTIES
    PASS_REGULAR_EXPRESSION "5 entities.*Sun.*directional light.*Camera.*camera fov 50 \\(active\\).*Floor")

add_test(NAME "e2e: lens_inspect lists a model" COMMAND lens_inspect ${LENS_RESOURCE_DIR}/models/sample.gltf)
set_tests_properties("e2e: lens_inspect lists a model" PROPERTIES PASS_REGULAR_EXPRESSION "Crate|Pyramid")

add_test(NAME "e2e: lens_inspect says so when a file is not there" COMMAND lens_inspect /definitely/not/here.json)
set_tests_properties("e2e: lens_inspect says so when a file is not there" PROPERTIES WILL_FAIL TRUE)

add_test(NAME "e2e: lens_offscreen writes a picture on the null backend"
    COMMAND lens_offscreen --backend null --output ${CMAKE_CURRENT_BINARY_DIR}/null.png --width 64 --height 36)
add_test(NAME "e2e: the picture of the null backend is a real PNG"
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/image_diff.py
            ${CMAKE_CURRENT_BINARY_DIR}/null.png ${CMAKE_CURRENT_BINARY_DIR}/null.png)
set_tests_properties("e2e: the picture of the null backend is a real PNG" PROPERTIES DEPENDS "e2e: lens_offscreen writes a picture on the null backend")

# --- The picture of the demo scene on a real GPU, against a golden picture (skipped without a GPU) ---------------------------------
add_test(NAME "e2e: the demo scene looks like the golden picture"
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/render_and_compare.py $<TARGET_FILE:lens_offscreen>
            ${CMAKE_CURRENT_SOURCE_DIR}/golden/demo_320x180.png ${CMAKE_CURRENT_SOURCE_DIR}/image_diff.py ${CMAKE_CURRENT_BINARY_DIR}/demo.png)
set_tests_properties("e2e: the demo scene looks like the golden picture" PROPERTIES SKIP_RETURN_CODE 77)

# --- The installed package works for someone else ---------------------------------------------------------------------------------------
# The installed library does not carry the Vulkan loader with it yet (see docs/roadmap.md, phase 10), so the program that uses it is told
# where the loader is, the way a user's machine has it installed system-wide.
find_package(Vulkan QUIET)
get_filename_component(LENS_VULKAN_LIBRARY_DIR "${Vulkan_LIBRARY}" DIRECTORY)
add_test(NAME "e2e: an installed Lens can be found and used by another project"
    COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DCONSUMER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/consumer
            -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/install_and_use -DLOADER_DIR=${LENS_VULKAN_LIBRARY_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/InstallAndUse.cmake)

# --- The same checks as the library's own: its exports and that the test files match the sources ------------------------------------
add_test(NAME "e2e: the library exports only the public entry points"
    COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:lens> -P ${CMAKE_SOURCE_DIR}/cmake/CheckExports.cmake)

# --- Programs that open a window and use the GPU: they run themselves with scripted keys, and fail on any validation error ----------------
# They briefly fill the screen (the window modes), so they are only registered when asked for: cmake -DLENS_E2E_WINDOWS=ON
option(LENS_E2E_WINDOWS "Also register the end-to-end tests that open windows (they need a display and a GPU, and flash the screen)" OFF)
if(LENS_E2E_WINDOWS)
    set(no_validation_errors "VUID|Validation Error")
    set(window_tests "e2e window: the testbed goes through all its settings keys" "e2e window: Collector goes through all its settings keys"
                     "e2e window: the demo resizes its window and the swapchain follows")
    add_test(NAME "e2e window: the testbed goes through all its settings keys" COMMAND lens_textures --selftest)
    set_tests_properties("e2e window: the testbed goes through all its settings keys" PROPERTIES
        PASS_REGULAR_EXPRESSION "Selftest finished" FAIL_REGULAR_EXPRESSION "${no_validation_errors}")
    add_test(NAME "e2e window: Collector goes through all its settings keys" COMMAND lens_collector --selftest)
    set_tests_properties("e2e window: Collector goes through all its settings keys" PROPERTIES
        PASS_REGULAR_EXPRESSION "Collector \\|" FAIL_REGULAR_EXPRESSION "${no_validation_errors}")
    add_test(NAME "e2e window: the demo resizes its window and the swapchain follows"
        COMMAND ${CMAKE_SOURCE_DIR}/scripts/selftest.sh $<TARGET_FILE:lens_demo>)
    set_tests_properties("e2e window: the demo resizes its window and the swapchain follows" PROPERTIES PASS_REGULAR_EXPRESSION "SELFTEST PASSED")
    set_tests_properties(${window_tests} PROPERTIES LABELS "e2e;window")
endif()

set_tests_properties(
    "e2e: Collector runs 120 frames headless"
    "e2e: lens_inspect lists a scene file"
    "e2e: lens_inspect lists a model"
    "e2e: lens_inspect says so when a file is not there"
    "e2e: lens_offscreen writes a picture on the null backend"
    "e2e: the picture of the null backend is a real PNG"
    "e2e: the demo scene looks like the golden picture"
    "e2e: an installed Lens can be found and used by another project"
    "e2e: the library exports only the public entry points"
    PROPERTIES LABELS e2e ENVIRONMENT "LENS_LOG=off")
