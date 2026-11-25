FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# Tests that need neither a GPU nor a window: the engine runs against the null backend.
add_executable(lens_tests engine_tests.cpp)
target_link_libraries(lens_tests PRIVATE Lens::engine Lens::rhi_null doctest::doctest)
lens_enable_warnings(lens_tests)
add_test(NAME lens_tests COMMAND lens_tests)
