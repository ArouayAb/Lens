FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# Most tests need neither a GPU nor a window: the engine runs against the null backend.
# gpu_tests.cpp is the exception: it renders headlessly with Vulkan and skips itself when there is no GPU.
add_executable(lens_tests engine_tests.cpp scene_tests.cpp platform_tests.cpp gpu_tests.cpp)
target_link_libraries(lens_tests PRIVATE Lens::engine Lens::platform Lens::backends Lens::rhi_null doctest::doctest)
lens_enable_warnings(lens_tests)
add_test(NAME lens_tests COMMAND lens_tests)
