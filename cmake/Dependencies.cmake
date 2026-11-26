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

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
set(ENTT_INSTALL OFF CACHE BOOL "" FORCE)
set(VMA_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw vma entt json stb cgltf spirv_reflect)

if(LENS_LOGGING)
    # spdlog formats and writes the log (to a rotating file, and warnings to the console). Used only inside internal/util/Log.cpp.
    lens_fetch(spdlog https://github.com/gabime/spdlog.git v1.15.3)
    set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
    set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
    set(SPDLOG_USE_STD_FORMAT ON CACHE BOOL "" FORCE) # std::format, not a bundled copy of fmt
    FetchContent_MakeAvailable(spdlog)
endif()
