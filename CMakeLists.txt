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
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw glm vma)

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
# Dependencies point downwards only:  engine -> rhi_vulkan -> platform, common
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
# Vulkan's depth range is 0..1 (OpenGL's is -1..1); tell GLM so its projection matrices match.
target_compile_definitions(lens_common PUBLIC GLM_FORCE_DEPTH_ZERO_TO_ONE)

# Window creation and (later) input and time. Knows nothing about graphics APIs.
lens_add_library(platform platform)
target_link_libraries(lens_platform PUBLIC glfw)

# The Vulkan implementation of the rendering layer.
lens_add_library(rhi_vulkan rhi/vulkan)
target_link_libraries(lens_rhi_vulkan
    PUBLIC Lens::common Lens::platform Vulkan::Vulkan
    PRIVATE GPUOpen::VulkanMemoryAllocator)
target_compile_definitions(lens_rhi_vulkan PRIVATE LENS_SHADER_DIR="${LENS_SHADER_OUT_DIR}")
add_dependencies(lens_rhi_vulkan lens_shaders)

# Application and renderer built on top of the rendering layer.
lens_add_library(engine engine)
target_link_libraries(lens_engine PUBLIC Lens::rhi_vulkan)

# --- Applications ---------------------------------------------------
add_executable(lens apps/sandbox/main.cpp)
target_link_libraries(lens PRIVATE Lens::engine)
lens_enable_warnings(lens)
