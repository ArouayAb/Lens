set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(doctest)

# GLM is only a reference for checking our own math (see unit/core/GlmReference.test.cpp). Nothing else uses it.
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(glm)

# --- How the tests are organised --------------------------------------------------------------------------------------------
# One executable per layer, made from every `*.test.cpp` below its folder (a new test file needs no edit here):
#   unit/         one file per class, in the same folders as internal/ (and include/lens/core for the math types)
#   integration/  several real classes working together (still without a window, mostly on the null backend)
#   api/          what a user of Lens can do: public headers and the shared library only
#   e2e/          the built programs, run as a user would (see e2e/CMakeLists.txt)
# Every doctest test case becomes a CTest test of its own, named "<layer>: <case>", and carries the label of its layer
# (`ctest -L unit`). A case that does not run exactly once and pass is a failure, so a name that cannot be found is never a silent pass.
# Cases that need a GPU skip themselves when there is none.
include(${doctest_SOURCE_DIR}/scripts/cmake/doctest.cmake)

# lens_add_test_suite(<target> <name> ROOT <folder> [LABEL <label>...] [EXCLUDE <folder>...] [LIBS ...] [INCLUDES ...] [DEFINES ...])
#   <name>  the prefix of the CTest names ("unit", or "collector unit"); LABEL defaults to the name
#   ROOT    the folder whose `*.test.cpp` files (searched below it) make the executable
#   EXCLUDE folders below ROOT whose test files belong to another suite
function(lens_add_test_suite target name)
    cmake_parse_arguments(ARG "" "ROOT" "LABEL;EXCLUDE;LIBS;INCLUDES;DEFINES" ${ARGN})
    if(NOT ARG_LABEL)
        set(ARG_LABEL ${name})
    endif()
    if(NOT IS_ABSOLUTE ${ARG_ROOT})
        set(ARG_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/${ARG_ROOT})
    endif()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${ARG_ROOT}/*.test.cpp")
    foreach(excluded ${ARG_EXCLUDE})
        list(FILTER sources EXCLUDE REGEX "^${ARG_ROOT}/${excluded}/")
    endforeach()
    add_executable(${target} ${sources} ${CMAKE_SOURCE_DIR}/tests/support/TestMain.cpp)
    target_link_libraries(${target} PRIVATE doctest::doctest ${ARG_LIBS})
    target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/tests/support ${ARG_INCLUDES})
    target_compile_definitions(${target} PRIVATE LENS_RESOURCE_DIR="${LENS_RESOURCE_DIR}" ${ARG_DEFINES})
    lens_enable_warnings(${target})
    doctest_discover_tests(${target}
        TEST_PREFIX "${name}: "
        PROPERTIES LABELS "${ARG_LABEL}" ENVIRONMENT "LENS_LOG=off" PASS_REGULAR_EXPRESSION "test cases: +1 \\| +1 passed \\| +0 failed")
endfunction()

# The public headers of Lens, for tests (and Collector's logic) that need nothing else. GLM is only a reference for checking our own math.
add_library(lens_headers INTERFACE)
target_include_directories(lens_headers INTERFACE ${CMAKE_SOURCE_DIR}/include)

lens_add_test_suite(lens_unit_tests unit ROOT unit LIBS lens_internal glm::glm)
lens_add_test_suite(lens_integration_tests integration ROOT integration LIBS lens_internal)
lens_add_test_suite(lens_api_tests api ROOT api LIBS Lens::lens)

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

# Every class has a unit test file at the same place as its source, and every unit test file belongs to a source.
add_test(NAME test_files_match_sources COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckTestFiles.cmake)
set_tests_properties(test_files_match_sources PROPERTIES LABELS checks)

# The programs that are built, run as a user would run them (see e2e/CMakeLists.txt).
add_subdirectory(e2e)

