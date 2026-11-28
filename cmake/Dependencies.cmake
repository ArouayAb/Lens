# The third-party code Lens is built from. Everything is fetched at configure time at a pinned version, and linked into the library statically:
# users of Lens need nothing but the library file. None of it is installed next to it.

find_package(Vulkan REQUIRED COMPONENTS glslc)

include(FetchContent)

# lens_fetch(<name> <git url> <tag or commit> [HEADER_ONLY])
#   HEADER_ONLY  the project is only used for its files: its own CMake file is not run (it only builds tests, or needs an old CMake)
function(lens_fetch name url tag)
    cmake_parse_arguments(ARG "HEADER_ONLY" "" "" ${ARGN})
    set(options "")
    string(LENGTH "${tag}" tag_length)
    if(NOT (tag_length EQUAL 40 AND tag MATCHES "^[0-9a-f]+$")) # a commit cannot be fetched shallowly; a tag can
        list(APPEND options GIT_SHALLOW TRUE)
    endif()
    if(ARG_HEADER_ONLY)
        list(APPEND options SOURCE_SUBDIR lens_header_only) # a folder that does not exist: nothing is added to the build
    endif()
    FetchContent_Declare(${name} GIT_REPOSITORY ${url} GIT_TAG ${tag} ${options} SYSTEM)
endfunction()

lens_fetch(glfw https://github.com/glfw/glfw.git 3.4)
lens_fetch(vma https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git v3.3.0)
lens_fetch(entt https://github.com/skypjack/entt.git v3.16.0)
lens_fetch(json https://github.com/nlohmann/json.git v3.11.3)
# stb has no releases, so it is pinned to a commit. It is plain header files.
lens_fetch(stb https://github.com/nothings/stb.git 6b5799bae8a1fe3792691ef4b72ae26434c3e799)
lens_fetch(cgltf https://github.com/jkuhlmann/cgltf.git v1.15 HEADER_ONLY)
# SPIRV-Reflect reads compiled shaders, so the engine can check that the C++ side (vertex layout, uniform block sizes, bind groups) matches what a
# shader really expects. It is two C files; its own CMake file is not used.
lens_fetch(spirv_reflect https://github.com/KhronosGroup/SPIRV-Reflect.git vulkan-sdk-1.4.363.0 HEADER_ONLY)

# miniaudio plays sound: it opens the sound device, decodes WAV, MP3 and FLAC, and mixes and positions the voices. One header file, used only inside
# internal/engine/assets/SoundFile.cpp (its code) and AudioImpl.cpp. stb_vorbis (in the stb files above) reads Ogg Vorbis, which miniaudio does not.
lens_fetch(miniaudio https://github.com/mackron/miniaudio.git 0.11.22 HEADER_ONLY)

# Jolt Physics simulates rigid bodies (gravity, collisions, stacking, friction). Its CMake project is in a sub-folder, and is built as a static library; it is used
# only inside internal/engine/physics/RigidBodyWorld.cpp.
FetchContent_Declare(jolt GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git GIT_TAG v5.3.0 GIT_SHALLOW TRUE SOURCE_SUBDIR Build SYSTEM)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
set(ENTT_INSTALL OFF CACHE BOOL "" FORCE)
set(VMA_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)
set(CPP_EXCEPTIONS_ENABLED ON CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
# Jolt's own profiler, debug renderer and object stream are in its optimised builds unless asked not to be. Lens uses none of them (it has its own profiler and its own
# debug drawing, and does not save bodies to files), and they cost speed even when idle. Debug builds keep them.
set(PROFILER_IN_DEBUG_AND_RELEASE ${LENS_JOLT_TOOLS} CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE ${LENS_JOLT_TOOLS} CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM ${LENS_JOLT_TOOLS} CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw vma entt json stb cgltf spirv_reflect miniaudio jolt)
# Jolt is built optimised even in a debug build: unoptimised it is about 100 times slower (8,000 bodies: 180 ms a step), and a physics step that costs more than its slot makes every frame
# run the most steps allowed, under 1 frame a second. Its own checks stay on (they are what the debug build is for); only the optimiser changes, and no definition that the compiled
# headers depend on does, so the code of Lens and Jolt still agree on the layout of every type.
# Not under ThreadSanitizer: Jolt's checked mutex reads, outside the lock, the id of the thread that holds it (to assert that a thread does not lock twice). That is a data race by the book, harmless,
# and the optimised build is quick enough to hit it in the physics tests; the unoptimised one is slow enough that it never shows.
if(NOT LENS_TSAN)
    target_compile_options(Jolt PRIVATE $<$<CONFIG:Debug>:-O2>)
endif()

if(LENS_LOGGING)
    # spdlog formats and writes the log (to a rotating file, and warnings to the console). Used only inside internal/util/diagnostics/Log.cpp.
    lens_fetch(spdlog https://github.com/gabime/spdlog.git v1.15.3)
    set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
    set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
    set(SPDLOG_USE_STD_FORMAT ON CACHE BOOL "" FORCE) # std::format, not a bundled copy of fmt
    FetchContent_MakeAvailable(spdlog)
endif()
