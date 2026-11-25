cmake_minimum_required(VERSION 3.25)
project(draft-vk LANGUAGES CXX)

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
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw glm)

# --- Sources --------------------------------------------------------
file(GLOB_RECURSE DVK_SOURCES CONFIGURE_DEPENDS "src/*.cpp")

file(GLOB_RECURSE DVK_HEADERS CONFIGURE_DEPENDS "headers/*.hpp")
set(DVK_INCLUDE_DIRS "")
foreach(h ${DVK_HEADERS})
    get_filename_component(dir ${h} PATH)
    list(APPEND DVK_INCLUDE_DIRS ${dir})
endforeach()
list(REMOVE_DUPLICATES DVK_INCLUDE_DIRS)

add_executable(vk-draft ${DVK_SOURCES})
target_include_directories(vk-draft PRIVATE ${DVK_INCLUDE_DIRS})
target_link_libraries(vk-draft PRIVATE Vulkan::Vulkan glfw glm::glm)

# --- Warnings -------------------------------------------------------
option(DVK_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
target_compile_options(vk-draft PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wshadow -Wold-style-cast -Wconversion -Wsign-conversion>
    $<$<AND:$<BOOL:${DVK_WARNINGS_AS_ERRORS}>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:-Werror>)

# --- Shaders: compile GLSL -> SPIR-V at build time ------------------
set(DVK_SHADER_SRC_DIR ${CMAKE_SOURCE_DIR}/resources/shaders)
set(DVK_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)
set(DVK_SHADERS shader.vert shader.frag)
set(DVK_SPIRV "")
foreach(s ${DVK_SHADERS})
    add_custom_command(
        OUTPUT ${DVK_SHADER_OUT_DIR}/${s}.spv
        COMMAND ${CMAKE_COMMAND} -E make_directory ${DVK_SHADER_OUT_DIR}
        COMMAND Vulkan::glslc ${DVK_SHADER_SRC_DIR}/${s} -o ${DVK_SHADER_OUT_DIR}/${s}.spv
        DEPENDS ${DVK_SHADER_SRC_DIR}/${s}
        COMMENT "Compiling ${s}")
    list(APPEND DVK_SPIRV ${DVK_SHADER_OUT_DIR}/${s}.spv)
endforeach()
add_custom_target(dvk_shaders DEPENDS ${DVK_SPIRV})
add_dependencies(vk-draft dvk_shaders)

# Tell the C++ code where the compiled shaders are
target_compile_definitions(vk-draft PRIVATE DVK_SHADER_DIR="${DVK_SHADER_OUT_DIR}")
