# Development tools that are programs (the Python ones are described in README.md). They link the static copy of the engine, because they use its
# internals (the summary of a profile), and are put next to the library in the build folder.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# lens_profile_compare BASELINE CURRENT: fails when the current run is slower (see docs/profiling.md).
add_executable(lens_profile_compare profile_compare/main.cpp)
target_link_libraries(lens_profile_compare PRIVATE lens_internal)
lens_enable_warnings(lens_profile_compare)

# lens_overhead: what a piece of the engine costs, by the method of #167 (paired rounds, an A/A noise floor, a gate against earlier results), see overhead/main.cpp and docs/profiling.md.
# The harness is main.cpp; each scenario is a file of its own in overhead/ (see Scenario.hpp).
file(GLOB LENS_OVERHEAD_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/overhead/*.cpp)
add_executable(lens_overhead ${LENS_OVERHEAD_SOURCES})
target_include_directories(lens_overhead PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(lens_overhead PRIVATE lens_internal)
lens_enable_warnings(lens_overhead)

# lens_texcompress: pictures into compressed textures (ASTC blocks in KTX2 files), see texcompress/main.cpp. It uses ARM's astcenc, which only this tool needs, so it is fetched here and not
# with the engine's own dependencies. LENS_BUILD_TEXTURE_TOOL=OFF skips it (and the download).
option(LENS_BUILD_TEXTURE_TOOL "Build lens_texcompress" ON)
if(LENS_BUILD_TEXTURE_TOOL)
    include(FetchContent)
    set(ASTCENC_CLI OFF CACHE BOOL "" FORCE)
    set(ASTCENC_SHAREDLIB OFF CACHE BOOL "" FORCE)
    set(ASTCENC_UNITTEST OFF CACHE BOOL "" FORCE)
    set(ASTCENC_UNIVERSAL_BUILD OFF CACHE BOOL "" FORCE)
    set(ASTCENC_ISA_NATIVE OFF CACHE BOOL "" FORCE)
    # One instruction set, the one of the machine the tool is built on (astcenc has a library for each).
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64|ARM64")
        set(ASTCENC_ISA_NEON ON CACHE BOOL "" FORCE)
        set(LENS_ASTCENC_TARGET astcenc-neon-static)
    else()
        set(ASTCENC_ISA_AVX2 ON CACHE BOOL "" FORCE)
        set(LENS_ASTCENC_TARGET astcenc-avx2-static)
    endif()
    FetchContent_Declare(astcenc GIT_REPOSITORY https://github.com/ARM-software/astc-encoder.git GIT_TAG 5.7.1 GIT_SHALLOW TRUE SYSTEM)
    FetchContent_MakeAvailable(astcenc)
    add_executable(lens_texcompress texcompress/main.cpp)
    target_link_libraries(lens_texcompress PRIVATE lens_internal ${LENS_ASTCENC_TARGET})
    target_include_directories(lens_texcompress PRIVATE ${astcenc_SOURCE_DIR}/Source)
    lens_enable_warnings(lens_texcompress)
endif()

# lens_meshlod: the levels of detail of glTF models, see meshlod/main.cpp. It uses zeux's meshoptimizer, which only this tool needs. LENS_BUILD_MESH_TOOL=OFF skips it (and the download).
option(LENS_BUILD_MESH_TOOL "Build lens_meshlod" ON)
if(LENS_BUILD_MESH_TOOL)
    include(FetchContent)
    set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
    set(MESHOPT_BUILD_GLTFPACK OFF CACHE BOOL "" FORCE)
    set(MESHOPT_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(meshoptimizer GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git GIT_TAG v1.3 GIT_SHALLOW TRUE SYSTEM)
    FetchContent_MakeAvailable(meshoptimizer)
    add_executable(lens_meshlod meshlod/main.cpp)
    target_link_libraries(lens_meshlod PRIVATE lens_internal meshoptimizer)
    lens_enable_warnings(lens_meshlod)
endif()
