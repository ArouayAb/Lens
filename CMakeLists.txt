cmake_minimum_required(VERSION 3.25)
project(Lens LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/Warnings.cmake)

# Coverage of the tests (clang source-based coverage), built with the `coverage` preset. The `coverage` target runs the tests of some layers and prints
# which lines of internal/ they ran, per file (see cmake/Coverage.cmake):  cmake --build --preset coverage --target coverage
option(LENS_COVERAGE "Instrument the build to measure which lines the tests run" OFF)
set(LENS_COVERAGE_LAYERS "unit" CACHE STRING "The test layers the coverage target runs: unit, integration, api (a list)")
if(LENS_COVERAGE)
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate)
endif()

# Logging of every function (see internal/util/Log.hpp and docs/logging.md). On in Debug builds, off in every other build type, where the
# macros expand to nothing and the logging library is not even fetched. A release build can still ask for it: -DLENS_LOGGING=ON.
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR NOT CMAKE_BUILD_TYPE)
    set(LENS_LOGGING_DEFAULT ON)
else()
    set(LENS_LOGGING_DEFAULT OFF)
endif()
option(LENS_LOGGING "Log the start and end of every function, with its arguments and result" ${LENS_LOGGING_DEFAULT})

# --- Dependencies ---------------------------------------------------
find_package(Vulkan REQUIRED COMPONENTS glslc)

include(FetchContent)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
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
# SPIRV-Reflect reads compiled shaders, so the engine can check that the C++ side (vertex layout, uniform block sizes, bind groups) matches what a
# shader really expects. It is two C files; its own CMake file is not used.
FetchContent_Declare(spirv_reflect
    GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Reflect.git
    GIT_TAG vulkan-sdk-1.4.363.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR lens_header_only
    SYSTEM)
if(LENS_LOGGING)
    # spdlog formats and writes the log (to a rotating file, and warnings to the console). Used only inside internal/Log.cpp.
    FetchContent_Declare(spdlog
        GIT_REPOSITORY https://github.com/gabime/spdlog.git
        GIT_TAG v1.15.3
        GIT_SHALLOW TRUE
        SYSTEM)
    set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
    set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(SPDLOG_INSTALL OFF CACHE BOOL "" FORCE)
    set(SPDLOG_USE_STD_FORMAT ON CACHE BOOL "" FORCE) # std::format, not a bundled copy of fmt
endif()
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
# Third-party code is linked into the library; none of it is installed next to it.
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)
set(ENTT_INSTALL OFF CACHE BOOL "" FORCE)
set(VMA_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw vma stb entt cgltf json spirv_reflect)
if(LENS_LOGGING)
    FetchContent_MakeAvailable(spdlog)
endif()

# --- Shaders: compile GLSL -> SPIR-V at build time, then embed the bytes in the library ----------
# The compiler (glslc) is needed to build Lens, never to run it: the library carries its shaders inside.
set(LENS_SHADER_SRC_DIR ${CMAKE_SOURCE_DIR}/resources/shaders)
set(LENS_SHADER_OUT_DIR ${CMAKE_BINARY_DIR}/shaders)
set(LENS_SHADERS mesh.vert mesh.frag overlay.vert overlay.frag debug.vert debug.frag tonemap.vert tonemap.frag shadow.vert shadow.frag envsky.vert envsky.frag envequirect.vert envequirect.frag envprefilter.vert envprefilter.frag sky.vert sky.frag)
# Shaders may #include files from resources/shaders/include (data shared by several shaders); editing one rebuilds the shaders.
file(GLOB LENS_SHADER_INCLUDES CONFIGURE_DEPENDS ${LENS_SHADER_SRC_DIR}/include/*.glsl)
set(LENS_SPIRV "")
foreach(s ${LENS_SHADERS})
    add_custom_command(
        OUTPUT ${LENS_SHADER_OUT_DIR}/${s}.spv
        COMMAND ${CMAKE_COMMAND} -E make_directory ${LENS_SHADER_OUT_DIR}
        COMMAND Vulkan::glslc -I ${LENS_SHADER_SRC_DIR}/include ${LENS_SHADER_SRC_DIR}/${s} -o ${LENS_SHADER_OUT_DIR}/${s}.spv
        DEPENDS ${LENS_SHADER_SRC_DIR}/${s} ${LENS_SHADER_INCLUDES}
        COMMENT "Compiling ${s}")
    list(APPEND LENS_SPIRV ${LENS_SHADER_OUT_DIR}/${s}.spv)
endforeach()

set(LENS_EMBEDDED_SHADERS_CPP ${CMAKE_BINARY_DIR}/generated/EmbeddedShaderData.cpp)
string(REPLACE ";" "," LENS_SHADERS_ARGUMENT "${LENS_SHADERS}")
add_custom_command(
    OUTPUT ${LENS_EMBEDDED_SHADERS_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${LENS_EMBEDDED_SHADERS_CPP} -DSHADER_DIR=${LENS_SHADER_OUT_DIR}
            -DSHADERS=${LENS_SHADERS_ARGUMENT} -P ${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake
    DEPENDS ${LENS_SPIRV} ${CMAKE_SOURCE_DIR}/cmake/EmbedShaders.cmake
    COMMENT "Embedding shaders into the library")

# The overlay's font is embedded the same way (see resources/fonts/README.md for its licence).
set(LENS_FONT_FILE ${CMAKE_SOURCE_DIR}/resources/fonts/RobotoMono-Regular.ttf)
set(LENS_EMBEDDED_FONT_CPP ${CMAKE_BINARY_DIR}/generated/EmbeddedFontData.cpp)
add_custom_command(
    OUTPUT ${LENS_EMBEDDED_FONT_CPP}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND} -DINPUT=${LENS_FONT_FILE} -DOUTPUT=${LENS_EMBEDDED_FONT_CPP} -DSYMBOL=embeddedFontData
            -P ${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake
    DEPENDS ${LENS_FONT_FILE} ${CMAKE_SOURCE_DIR}/cmake/EmbedBinary.cmake
    COMMENT "Embedding the overlay font into the library")

# --- The library ----------------------------------------------------
# Lens ships as ONE shared library (lens.dll, liblens.dylib, liblens.so) plus the headers in include/lens/.
# Everything in internal/ is private: it is compiled into the library with hidden symbols, and only what is marked LENS_API
# (the public interfaces' factory functions) can be reached from outside. All third-party code (GLFW, EnTT, VMA,
# cgltf, stb, json) is linked in statically, so users need nothing but the library file.
# The internals are compiled once as an object library, then linked twice: into the shared library, and into a static
# one (lens_internal) that the white-box tests use to reach the private classes.

# SPIRV-Reflect is C code from outside: it gets its own small library, without our warning flags (some of which are C++ only).
add_library(lens_spirv_reflect STATIC ${spirv_reflect_SOURCE_DIR}/spirv_reflect.c)
target_include_directories(lens_spirv_reflect SYSTEM PUBLIC ${spirv_reflect_SOURCE_DIR})
set_target_properties(lens_spirv_reflect PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_compile_options(lens_spirv_reflect PRIVATE -w)

file(GLOB_RECURSE LENS_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/internal/*.cpp")
if(APPLE)
    # The one piece of Objective-C++: macOS' native full screen (internal/platform/MacFullscreen.mm).
    # It is compiled as C++ with the compiler told to read Objective-C++, so no extra language has to be enabled (GLFW brings its own).
    list(APPEND LENS_SOURCES ${CMAKE_SOURCE_DIR}/internal/platform/MacFullscreen.mm)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/internal/platform/MacFullscreen.mm PROPERTIES
        LANGUAGE CXX COMPILE_OPTIONS "-x;objective-c++;-fobjc-arc")
endif()
add_library(lens_objects OBJECT ${LENS_SOURCES} ${LENS_EMBEDDED_SHADERS_CPP} ${LENS_EMBEDDED_FONT_CPP})
target_include_directories(lens_objects
    PUBLIC ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/internal)
target_include_directories(lens_objects SYSTEM PRIVATE ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR})
target_link_libraries(lens_objects PUBLIC glfw Vulkan::Vulkan EnTT::EnTT nlohmann_json::nlohmann_json GPUOpen::VulkanMemoryAllocator lens_spirv_reflect)
target_compile_definitions(lens_objects PUBLIC LENS_BUILDING_LIBRARY LENS_LOGGING=$<BOOL:${LENS_LOGGING}>)
if(LENS_LOGGING)
    target_link_libraries(lens_objects PRIVATE spdlog::spdlog_header_only)
endif()
if(WIN32)
    target_link_libraries(lens_objects PUBLIC psapi) # process memory (GetProcessMemoryInfo)
endif()
set_target_properties(lens_objects PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
lens_enable_warnings(lens_objects)

add_library(lens SHARED $<TARGET_OBJECTS:lens_objects>)
add_library(Lens::lens ALIAS lens)
target_link_libraries(lens PRIVATE lens_objects)
target_include_directories(lens PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
set_target_properties(lens PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    VERSION 0.2.0
    SOVERSION 0)
# Once installed, the library looks for the libraries it depends on in its own folder first, so a program can ship
# them next to it.
if(APPLE)
    set_target_properties(lens PROPERTIES INSTALL_RPATH "@loader_path")
elseif(UNIX)
    set_target_properties(lens PROPERTIES INSTALL_RPATH "$ORIGIN")
endif()

# Third-party code is linked in statically; keep its symbols out of the public surface.
if(APPLE)
    target_link_options(lens PRIVATE "LINKER:-exported_symbols_list,${CMAKE_SOURCE_DIR}/cmake/exports.txt")
elseif(NOT WIN32)
    target_link_options(lens PRIVATE "LINKER:--exclude-libs,ALL")
endif()

add_library(lens_internal STATIC $<TARGET_OBJECTS:lens_objects>)
target_link_libraries(lens_internal PUBLIC lens_objects)
target_include_directories(lens_internal PUBLIC ${CMAKE_SOURCE_DIR}/internal)
target_compile_definitions(lens_internal PUBLIC LENS_STATIC)

# The main() of a game that lets the engine run it (see include/lens/Application.hpp): link it next to Lens::lens.
add_library(lens_main STATIC main/lens_main.cpp)
add_library(Lens::main ALIAS lens_main)
target_link_libraries(lens_main PUBLIC lens)
set_target_properties(lens_main PROPERTIES EXPORT_NAME main) # Lens::main once installed
lens_enable_warnings(lens_main)

include(cmake/LensGame.cmake) # lens_add_game(): the helper that games use (installed with the package)

# Where the sample models and scenes live; used by the examples and the tests.
set(LENS_RESOURCE_DIR ${CMAKE_SOURCE_DIR}/resources)

# --- Tests ----------------------------------------------------------
enable_testing()
add_subdirectory(tests)

# --- Examples: programs written against the public API only --------------
# They link the shared library and see only include/lens/, exactly like a user's game would.
function(lens_add_example name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE Lens::lens)
    target_compile_definitions(${name} PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}")
    lens_enable_warnings(${name})
endfunction()

# Programs the engine runs (no main of their own): see lens_add_game in cmake/LensGame.cmake.
function(lens_add_example_game name source project)
    lens_add_game(${name} SOURCES ${source} PROJECT ${project})
    target_compile_definitions(${name} PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}")
    lens_enable_warnings(${name})
endfunction()

lens_add_example_game(lens_hello examples/hello/main.cpp examples/hello/lens.json)       # one Entity class and a scene: a spinning cube
lens_add_example_game(lens_demo examples/demo/main.cpp examples/demo/lens.json)          # the windowed demo (mise run run)
lens_add_example(lens_offscreen examples/offscreen/main.cpp)   # renders to a PNG without a window
lens_add_example(lens_inspect examples/inspect/main.cpp)   # lists what a scene or model contains
lens_add_example_game(lens_textures examples/textures/main.cpp examples/textures/lens.json) # mipmaps, anisotropy, nearest vs linear

# --- A small game built on the public API (also serves as a test of the engine) ---
add_subdirectory(games/collector)

# --- Install: the library file, the public headers and a CMake package ---
#   cmake --install build --prefix /some/where
# Users then drop /some/where/lib/liblens.* next to their program (or use find_package(Lens) and link Lens::lens).
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS lens lens_main EXPORT LensTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
# The font inside the library has a licence that has to travel with it.
install(FILES cmake/LensGame.cmake DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)
install(FILES resources/fonts/OFL.txt RENAME RobotoMono-OFL.txt DESTINATION ${CMAKE_INSTALL_DATADIR}/lens/licenses)
install(DIRECTORY include/lens DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} FILES_MATCHING PATTERN "*.hpp")
install(EXPORT LensTargets NAMESPACE Lens:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/LensConfigVersion.cmake
    VERSION 0.2.0 COMPATIBILITY SameMinorVersion)
configure_file(cmake/LensConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/LensConfig.cmake COPYONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/LensConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/LensConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Lens)

if(LENS_COVERAGE)
    add_custom_target(coverage
        COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DCTEST_COMMAND=${CMAKE_CTEST_COMMAND}
                "-DLAYERS=${LENS_COVERAGE_LAYERS}" -P ${CMAKE_SOURCE_DIR}/cmake/Coverage.cmake
        DEPENDS lens_unit_tests lens_integration_tests lens_api_tests
        USES_TERMINAL
        COMMENT "Running the tests and measuring which lines they run")
endif()
