# The name of a test is how ctest finds it, and ctest splits a list at a semicolon: a TEST_CASE with a ';' in its name is discovered as two tests that cannot be run. This fails when one has.
# Run as a CTest test (see tests/CMakeLists.txt): cmake -DSOURCE_DIR=<repository> -P cmake/CheckTestNames.cmake
cmake_minimum_required(VERSION 3.25)

if(NOT SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is not set")
endif()

file(GLOB_RECURSE test_files ${SOURCE_DIR}/tests/*.cpp ${SOURCE_DIR}/zoom/tests/*.cpp ${SOURCE_DIR}/games/*/tests/*.cpp)
set(problems "")
foreach(file ${test_files})
    # "[" and "]" are list characters too: read the file as lines, and the semicolons of a line are protected by replacing them first.
    file(STRINGS ${file} lines REGEX "TEST_CASE\\(\"[^\"]*;[^\"]*\"")
    foreach(line ${lines})
        list(APPEND problems "${file}: ${line}")
    endforeach()
endforeach()
if(problems)
    string(REPLACE ";" "\n  " text "${problems}")
    message(FATAL_ERROR "A test name must not hold a semicolon (ctest splits it in two): use a comma or an 'and'.\n  ${text}")
endif()
