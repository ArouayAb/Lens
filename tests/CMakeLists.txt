FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# Most tests need neither a GPU nor a window: the engine runs against the null backend.
# gpu_tests.cpp is the exception: it renders headlessly with Vulkan and skips itself when there is no GPU.
add_executable(lens_tests engine_tests.cpp scene_tests.cpp script_tests.cpp platform_tests.cpp gpu_tests.cpp)
target_link_libraries(lens_tests PRIVATE Lens::engine Lens::platform Lens::backends Lens::rhi_null doctest::doctest)
lens_enable_warnings(lens_tests)
add_dependencies(lens_tests lens_example_plugin) # the plugin test loads the built library
target_compile_definitions(lens_tests PRIVATE LENS_EXAMPLE_PLUGIN="$<TARGET_FILE:lens_example_plugin>")
add_test(NAME lens_tests COMMAND lens_tests)
