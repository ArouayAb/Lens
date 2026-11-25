set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# GLM is only a reference for checking our own math (see math_tests.cpp). Nothing else uses it.
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(glm)

# The tests a user of Lens could write: public headers and the shared library only. Most run headless on the null
# backend (no GPU); the picture tests use Vulkan and skip themselves when there is no GPU.
add_executable(lens_api_tests api_tests.cpp)
target_link_libraries(lens_api_tests PRIVATE Lens::lens doctest::doctest)
target_compile_definitions(lens_api_tests PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}")
lens_enable_warnings(lens_api_tests)
add_test(NAME lens_api_tests COMMAND lens_api_tests)

# White-box tests of the private parts: they link the static copy of the internals.
add_executable(lens_internal_tests internal_tests.cpp)
target_link_libraries(lens_internal_tests PRIVATE lens_internal doctest::doctest)
target_compile_definitions(lens_internal_tests PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}")
lens_enable_warnings(lens_internal_tests)
add_test(NAME lens_internal_tests COMMAND lens_internal_tests)

# Our own math types, checked against GLM. Needs only the headers of the public math types.
add_library(lens_headers INTERFACE)
target_include_directories(lens_headers INTERFACE ${CMAKE_SOURCE_DIR}/include)
add_executable(lens_math_tests math_tests.cpp)
target_link_libraries(lens_math_tests PRIVATE lens_headers glm::glm doctest::doctest)
lens_enable_warnings(lens_math_tests)
add_test(NAME lens_math_tests COMMAND lens_math_tests)

# Every public header must compile on its own (one that only works after another header was included is a bug).
# The core headers must also need nothing but the standard library. Each header is compiled in a file of its own
# that sees only include/ : a header that pulls in GLM, EnTT, GLFW or a graphics API fails to build here.
file(GLOB LENS_PUBLIC_HEADERS CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/include/lens/*.hpp" "${CMAKE_SOURCE_DIR}/include/lens/core/*.hpp")
set(LENS_HEADER_CHECKS "")
foreach(header ${LENS_PUBLIC_HEADERS})
    file(RELATIVE_PATH relative ${CMAKE_SOURCE_DIR}/include ${header})
    string(REPLACE "/" "_" check_name ${relative})
    set(check_file ${CMAKE_CURRENT_BINARY_DIR}/header_checks/check_${check_name}.cpp)
    file(GENERATE OUTPUT ${check_file} CONTENT "#include <${relative}>\n")
    list(APPEND LENS_HEADER_CHECKS ${check_file})
endforeach()
add_library(lens_header_checks OBJECT ${LENS_HEADER_CHECKS})
set_source_files_properties(${LENS_HEADER_CHECKS} PROPERTIES GENERATED TRUE)
target_link_libraries(lens_header_checks PRIVATE lens_headers)
lens_enable_warnings(lens_header_checks)

# The library may export only its public entry points (createEngine, version, lastError, loadSettings, saveSettings):
# GLFW, EnTT, Vulkan and the engine's own classes must stay hidden.
add_test(NAME lens_exports COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:lens> -P ${CMAKE_SOURCE_DIR}/cmake/CheckExports.cmake)
