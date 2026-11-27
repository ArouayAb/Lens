# Development tools that are programs (the Python ones are described in README.md). They link the static copy of the engine, because they use its
# internals (the summary of a profile), and are put next to the library in the build folder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# lens_profile_compare BASELINE CURRENT: fails when the current run is slower (see docs/profiling.md).
add_executable(lens_profile_compare profile_compare/main.cpp)
target_link_libraries(lens_profile_compare PRIVATE lens_internal)
lens_enable_warnings(lens_profile_compare)
