# How the tests are built: the test libraries and lens_add_test_suite(), used by tests/ and by games (Collector has tests of its own).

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
