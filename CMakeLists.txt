cmake_minimum_required(VERSION 3.25)

# The version is written once, in include/lens/Api.hpp (LENS_VERSION_MAJOR, _MINOR, _PATCH); the library, its package and Lens::version() all follow it.
file(READ ${CMAKE_CURRENT_LIST_DIR}/include/lens/Api.hpp LENS_API_HEADER)
foreach(part MAJOR MINOR PATCH)
    if(NOT LENS_API_HEADER MATCHES "#define LENS_VERSION_${part} ([0-9]+)")
        message(FATAL_ERROR "include/lens/Api.hpp does not define LENS_VERSION_${part}")
    endif()
    set(LENS_VERSION_${part} ${CMAKE_MATCH_1})
endforeach()
project(Lens VERSION ${LENS_VERSION_MAJOR}.${LENS_VERSION_MINOR}.${LENS_VERSION_PATCH} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/Warnings.cmake)

# Memory and undefined-behaviour checks (AddressSanitizer + UndefinedBehaviorSanitizer), built with the `sanitize` preset. Slower, and meant to be
# run by the tests: a heap overflow, a use after free, a signed overflow or a bad cast becomes a failing test instead of a rare crash.
option(LENS_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(LENS_SANITIZE)
    set(LENS_SANITIZER_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_compile_options(${LENS_SANITIZER_FLAGS})
    add_link_options(${LENS_SANITIZER_FLAGS})
endif()

# Data races between threads (ThreadSanitizer), built with the `tsan` preset. The engine uses worker threads for the physics, and this is what finds a thread reading what another is writing. It cannot be
# combined with the memory checks above (each wants to own the memory the program uses), and it is slower still.
option(LENS_TSAN "Build with ThreadSanitizer" OFF)
if(LENS_TSAN)
    if(LENS_SANITIZE)
        message(FATAL_ERROR "LENS_TSAN and LENS_SANITIZE cannot be used together (ThreadSanitizer and AddressSanitizer each want to own the memory): use the tsan and the sanitize presets one at a time")
    endif()
    set(LENS_TSAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
    add_compile_options(${LENS_TSAN_FLAGS})
    add_link_options(${LENS_TSAN_FLAGS})
endif()

# The inspection server (read first: it decides the default of the log).
option(LENS_INSPECT "Build the inspection server (zoom/server/): a socket a tool can use to look into and step a running engine. The release preset turns it off: nothing of it is in a release binary" ON)
# The log (see internal/util/diagnostics/Log.hpp and docs/logging.md). On in Debug builds and in every build that has the inspection server (an engine that is inspected tells its warnings and errors to the tool),
# off in the others (the release preset), where the macros expand to nothing and the logging library is not even fetched. A release build can still ask for it: -DLENS_LOGGING=ON.
if(CMAKE_BUILD_TYPE STREQUAL "Debug" OR NOT CMAKE_BUILD_TYPE OR LENS_INSPECT)
    set(LENS_LOGGING_DEFAULT ON)
else()
    set(LENS_LOGGING_DEFAULT OFF)
endif()
option(LENS_LOGGING "Log the start and end of every function, with its arguments and result" ${LENS_LOGGING_DEFAULT})

# Speed options (what they gave, measured: the decision log, "Phase 16"). They only matter for optimised builds.
option(LENS_JOLT_TOOLS "Keep Jolt's own profiler, debug drawing and object stream in optimised builds (Lens uses none of them; they cost speed)" OFF)
option(LENS_LTO "Link-time optimisation of the engine (optimised builds; the release preset turns it on)" OFF)
option(LENS_COUNT_ALLOCATIONS "Count what the engine allocates, per frame and per scope (see util/AllocationCounter.hpp; the profile preset turns it on). Costs a little on every allocation" OFF)

# --- Dependencies and generated sources -----------------------------
include(cmake/Dependencies.cmake) # GLFW, VMA, EnTT, ... fetched and pinned
include(cmake/Shaders.cmake)      # the shaders and the font, compiled and embedded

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

# stb_vorbis is C code from outside, like SPIRV-Reflect: a small library of its own (no push-data API, no 16-bit conversion: Lens reads floats).
add_library(lens_stb_vorbis STATIC ${stb_SOURCE_DIR}/stb_vorbis.c)
target_include_directories(lens_stb_vorbis SYSTEM PUBLIC ${stb_SOURCE_DIR})
target_compile_definitions(lens_stb_vorbis PUBLIC STB_VORBIS_NO_PUSHDATA_API STB_VORBIS_NO_INTEGER_CONVERSION)
set_target_properties(lens_stb_vorbis PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_compile_options(lens_stb_vorbis PRIVATE -w)

file(GLOB_RECURSE LENS_SOURCES CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/internal/*.cpp")
if(NOT LENS_INSPECT)
    list(FILTER LENS_SOURCES EXCLUDE REGEX "^${CMAKE_SOURCE_DIR}/internal/engine/runtime/(Zoom|Trace)Adapter\\.")
endif()
if(APPLE)
    # The one piece of Objective-C++: macOS' native full screen (internal/platform/window/MacFullscreen.mm).
    # It is compiled as C++ with the compiler told to read Objective-C++, so no extra language has to be enabled (GLFW brings its own).
    list(APPEND LENS_SOURCES ${CMAKE_SOURCE_DIR}/internal/platform/window/MacFullscreen.mm)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/internal/platform/window/MacFullscreen.mm PROPERTIES
        LANGUAGE CXX COMPILE_OPTIONS "-x;objective-c++;-fobjc-arc")
endif()
add_library(lens_objects OBJECT ${LENS_SOURCES} ${LENS_EMBEDDED_SHADERS_CPP} ${LENS_EMBEDDED_FONT_CPP})
target_include_directories(lens_objects
    PUBLIC ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/internal)
target_include_directories(lens_objects SYSTEM PRIVATE ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR} ${miniaudio_SOURCE_DIR})
target_link_libraries(lens_objects PUBLIC glfw Vulkan::Vulkan EnTT::EnTT nlohmann_json::nlohmann_json GPUOpen::VulkanMemoryAllocator lens_spirv_reflect lens_stb_vorbis Jolt)
target_compile_definitions(lens_objects PUBLIC MA_NO_RESOURCE_MANAGER MA_NO_ENCODING MA_NO_GENERATION LENS_BUILDING_LIBRARY LENS_LOGGING=$<BOOL:${LENS_LOGGING}> LENS_COUNT_ALLOCATIONS=$<BOOL:${LENS_COUNT_ALLOCATIONS}> LENS_INSPECT=$<BOOL:${LENS_INSPECT}>)
if(LENS_LOGGING)
    target_link_libraries(lens_objects PRIVATE spdlog::spdlog_header_only)
endif()
if(APPLE)
    target_link_libraries(lens_objects PUBLIC "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox") # the sound device (miniaudio)
endif()
if(WIN32)
    target_link_libraries(lens_objects PUBLIC psapi) # process memory (GetProcessMemoryInfo)
endif()
set_target_properties(lens_objects PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON)
lens_enable_warnings(lens_objects)
if(LENS_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT LENS_IPO_SUPPORTED OUTPUT LENS_IPO_OUTPUT LANGUAGES CXX)
    if(LENS_IPO_SUPPORTED)
        # Only the optimised configurations: a debug build is for stepping through the code.
        set_property(TARGET lens_objects PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        set_property(TARGET lens_objects PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO TRUE)
    else()
        message(WARNING "LENS_LTO: link-time optimisation is not supported here: ${LENS_IPO_OUTPUT}")
    endif()
endif()

add_library(lens SHARED $<TARGET_OBJECTS:lens_objects>)
add_library(Lens::lens ALIAS lens)
target_link_libraries(lens PRIVATE lens_objects)
target_include_directories(lens PUBLIC
    $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
set_target_properties(lens PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})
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

# The main() of a game that lets the engine run it (see include/lens/app/Application.hpp): link it next to Lens::lens.
add_library(lens_main STATIC main/lens_main.cpp)
add_library(Lens::main ALIAS lens_main)
target_link_libraries(lens_main PUBLIC lens)
set_target_properties(lens_main PROPERTIES EXPORT_NAME main) # Lens::main once installed
lens_enable_warnings(lens_main)

include(cmake/LensGame.cmake) # lens_add_game(): the helper that games use (installed with the package)

# Where the sample models and scenes live; used by the examples and the tests.
set(LENS_RESOURCE_DIR ${CMAKE_SOURCE_DIR}/resources)

# The public headers of Lens alone, for what needs nothing else (the header checks, Collector's logic).
add_library(lens_headers INTERFACE)
target_include_directories(lens_headers INTERFACE ${CMAKE_SOURCE_DIR}/include)

# --- Tests, examples, the sample game -----------------------------------
include(cmake/LensTesting.cmake) # lens_add_test_suite()
enable_testing()
if(LENS_INSPECT)
    add_subdirectory(zoom) # the inspection server as a library of its own; the engine links it (and its adapter is built) only with LENS_INSPECT
    target_link_libraries(lens_objects PUBLIC zoom_server)
endif()
add_subdirectory(tests)
add_subdirectory(examples)
add_subdirectory(tools)
add_subdirectory(games/collector) # a small game built on the public API (also serves as a test of the engine)
add_subdirectory(games/bench)     # the benchmark: a game that pushes the engine to its limits and scores it

include(cmake/Install.cmake)
