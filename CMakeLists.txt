cmake_minimum_required(VERSION 3.25)
project(Lens LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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

# --- Sources --------------------------------------------------------
file(GLOB_RECURSE LENS_SOURCES CONFIGURE_DEPENDS "src/*.cpp")

file(GLOB_RECURSE LENS_HEADERS CONFIGURE_DEPENDS "headers/*.hpp")
set(LENS_INCLUDE_DIRS "")
foreach(h ${LENS_HEADERS})
    get_filename_component(dir ${h} PATH)
    list(APPEND LENS_INCLUDE_DIRS ${dir})
endforeach()
list(REMOVE_DUPLICATES LENS_INCLUDE_DIRS)

add_executable(lens ${LENS_SOURCES})
target_include_directories(lens PRIVATE ${LENS_INCLUDE_DIRS})
target_link_libraries(lens PRIVATE Vulkan::Vulkan glfw glm::glm GPUOpen::VulkanMemoryAllocator)

# --- Warnings -------------------------------------------------------
option(LENS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
target_compile_options(lens PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wshadow -Wold-style-cast -Wconversion -Wsign-conversion>
    $<$<AND:$<BOOL:${LENS_WARNINGS_AS_ERRORS}>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:-Werror>)

# --- Shaders: compile GLSL -> SPIR-V at build time ------------------
set(LENS_SHADER_SRC_DIR ${CMAKE_SOURCE_DIR}/resources/shaders)
set(LENS_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)
set(LENS_SHADERS shader.vert shader.frag)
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
add_dependencies(lens lens_shaders)

# Tell the C++ code where the compiled shaders are
target_compile_definitions(lens PRIVATE LENS_SHADER_DIR="${LENS_SHADER_OUT_DIR}")
