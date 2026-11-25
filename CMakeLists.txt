cmake_minimum_required(VERSION 3.25)
project(Lens LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/Warnings.cmake)

# --- Dependencies ---------------------------------------------------
find_package(Vulkan REQUIRED COMPONENTS glslc)

include(FetchContent)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_Declare(vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.3.0
    GIT_SHALLOW TRUE
    SYSTEM)
# stb has no releases, so it is pinned to a commit. It is plain header files, there is nothing to build.
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 6b5799bae8a1fe3792691ef4b72ae26434c3e799
    SYSTEM)
FetchContent_Declare(entt
    GIT_REPOSITORY https://github.com/skypjack/entt.git
    GIT_TAG v3.16.0
    GIT_SHALLOW TRUE
    SYSTEM)
# cgltf is a single header; its own CMake file only builds tests (and needs an old CMake), so it is not added.
FetchContent_Declare(cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG v1.15
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR lens_header_only
    SYSTEM)
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
    SYSTEM)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw glm vma stb entt cgltf json)

# --- Shaders: compile GLSL -> SPIR-V at build time ------------------
set(LENS_SHADER_SRC_DIR ${CMAKE_SOURCE_DIR}/resources/shaders)
set(LENS_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)
set(LENS_SHADERS mesh.vert mesh.frag)
set(LENS_SPIRV "")
foreach(s ${LENS_SHADERS})
    add_custom_command(
        OUTPUT ${LENS_SHADER_OUT_DIR}/${s}.spv
        COMMAND ${CMAKE_COMMAND} -E make_directory ${LENS_SHADER_OUT_DIR}
        COMMAND Vulkan::glslc ${LENS_SHADER_SRC_DIR}/${s} -o ${LENS_SHADER_OUT_DIR}/${s}.spv
        DEPENDS ${LENS_SHADER_SRC_DIR}/${s}
        COMMENT "Compiling ${s}")
    list(APPEND LENS_SPIRV ${LENS_SHADER_OUT_DIR}/${s}.spv)
endforeach()
add_custom_target(lens_shaders DEPENDS ${LENS_SPIRV})

# --- Libraries ------------------------------------------------------
# Dependencies point downwards only:  engine -> rhi, platform, common    backends -> rhi_vulkan, rhi_null -> rhi, common
# Public headers live in include/lens/<module>/, implementation in src/<module>/.

function(lens_add_library name)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/${ARGV1}/*.cpp")
    add_library(lens_${name} STATIC ${sources})
    add_library(Lens::${name} ALIAS lens_${name})
    target_include_directories(lens_${name} PUBLIC ${CMAKE_SOURCE_DIR}/include)
    lens_enable_warnings(lens_${name})
endfunction()

# Types shared by every layer: vertices, mesh and image data, the Immovable base class. No graphics API here.
lens_add_library(common common)
target_link_libraries(lens_common PUBLIC glm::glm)
target_include_directories(lens_common SYSTEM PRIVATE ${stb_SOURCE_DIR}) # image loading and writing
# Vulkan's depth range is 0..1 (OpenGL's is -1..1); tell GLM so its projection matrices match.
target_compile_definitions(lens_common PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

# The API-neutral rendering interface: buffers, textures, pipelines, command lists, render targets.
# Header-only, plain C++, no graphics API. Backends implement it; the engine only ever sees this.
add_library(lens_rhi INTERFACE)
add_library(Lens::rhi ALIAS lens_rhi)
target_include_directories(lens_rhi INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lens_rhi INTERFACE Lens::common)

# Window creation and (later) input and time. Knows nothing about graphics APIs.
lens_add_library(platform platform)
target_link_libraries(lens_platform PUBLIC glfw)

# The Vulkan implementation of the rendering interface. Does not know the platform library; it needs GLFW only
# to create a surface from the window pointer it is given.
lens_add_library(rhi_vulkan rhi/vulkan)
target_link_libraries(lens_rhi_vulkan
    PUBLIC Lens::rhi Lens::common Vulkan::Vulkan
    PRIVATE glfw GPUOpen::VulkanMemoryAllocator)
target_compile_definitions(lens_rhi_vulkan PRIVATE LENS_SHADER_DIR="${LENS_SHADER_OUT_DIR}")
add_dependencies(lens_rhi_vulkan lens_shaders)

# A backend that does no GPU work: it validates how the interface is used and counts what is drawn.
lens_add_library(rhi_null rhi/null)
target_link_libraries(lens_rhi_null PUBLIC Lens::rhi)

# Picks the backend. The only library that links all of them.
lens_add_library(backends backends)
target_link_libraries(lens_backends PUBLIC Lens::rhi PRIVATE Lens::rhi_vulkan Lens::rhi_null)

# Application, renderer and scene. Talks to graphics only through Lens::rhi, so it cannot even include
# Vulkan headers (they are not on its include path).
lens_add_library(engine engine)
target_link_libraries(lens_engine
    PUBLIC Lens::rhi Lens::platform Lens::common EnTT::EnTT
    PRIVATE nlohmann_json::nlohmann_json ${CMAKE_DL_LIBS})
target_include_directories(lens_engine SYSTEM PRIVATE ${cgltf_SOURCE_DIR}) # glTF parsing
# Where the sample models live; used by the applications and the tests.
target_compile_definitions(lens_engine PUBLIC LENS_RESOURCE_DIR="${CMAKE_SOURCE_DIR}/resources")

# --- Tests ----------------------------------------------------------
enable_testing()
add_subdirectory(tests)

# --- Applications ---------------------------------------------------
add_executable(lens apps/sandbox/main.cpp)
target_link_libraries(lens PRIVATE Lens::engine Lens::backends)
lens_enable_warnings(lens)

# Prints what a scene file or glTF model contains. Needs no GPU: it uses the null backend.
add_executable(lens_inspect apps/inspect/main.cpp)
target_link_libraries(lens_inspect PRIVATE Lens::engine Lens::rhi_null)
lens_enable_warnings(lens_inspect)

# An example of a plugin: a shared library that adds a script to the engine without recompiling it.
# It links the engine so it is built with the very same settings (see the notes in Plugin.hpp).
add_library(lens_example_plugin MODULE plugins/example/ExamplePlugin.cpp)
target_link_libraries(lens_example_plugin PRIVATE Lens::engine)
set_target_properties(lens_example_plugin PROPERTIES PREFIX "" OUTPUT_NAME example_plugin)
lens_enable_warnings(lens_example_plugin)

# Renders the scene to a PNG without a window.
add_executable(lens_headless apps/headless/main.cpp)
target_link_libraries(lens_headless PRIVATE Lens::engine Lens::backends)
lens_enable_warnings(lens_headless)
