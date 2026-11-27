# Examples: programs written against the public API only. They link the shared library and see only include/lens/, exactly like a user's game would.
# Their executables are put next to the library in the build folder (./build/lens_demo).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# lens_add_example(<target> <source> [PROJECT <lens.json>])
#   With PROJECT the engine runs the program (it has no main of its own, see lens_add_game in cmake/LensGame.cmake); without, it has its own main.
function(lens_add_example target source)
    cmake_parse_arguments(ARG "" "PROJECT" "" ${ARGN})
    if(ARG_PROJECT)
        lens_add_game(${target} SOURCES ${source} PROJECT ${ARG_PROJECT})
    else()
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE Lens::lens)
    endif()
    target_compile_definitions(${target} PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}")
    lens_enable_warnings(${target})
endfunction()

lens_add_example(lens_hello hello/main.cpp PROJECT hello/lens.json)             # one Entity class and a scene: a spinning cube
lens_add_example(lens_demo demo/main.cpp PROJECT demo/lens.json)                # the windowed demo (mise run run)
lens_add_example(lens_textures textures/main.cpp PROJECT textures/lens.json)    # mipmaps, anisotropy, nearest vs linear
lens_add_example(lens_stress stress/main.cpp PROJECT stress/lens.json)              # many cubes, lights and bodies, sized on the command line, for the profiler
lens_add_example(lens_offscreen offscreen/main.cpp)                             # renders to a PNG without a window
lens_add_example(lens_inspect inspect/main.cpp)                                 # lists what a scene or model contains
