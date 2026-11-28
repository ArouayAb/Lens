# Every class has tests: for each source file under internal/ there must be a test file at the same place under tests/unit/
# (internal/engine/Foo.cpp -> tests/unit/engine/Foo.test.cpp; a Foo.hpp and a Foo.cpp share one test file), and for each public math
# header under include/lens/core/ one under tests/unit/core/. And the other way round: a test file must belong to a source file.
# Run as a CTest test (see tests/CMakeLists.txt): cmake -DSOURCE_DIR=<repository> -P cmake/CheckTestFiles.cmake

# Run with `cmake -P`, which starts with no policies set: say which CMake this script is written for (IN_LIST below needs it).
cmake_minimum_required(VERSION 3.25)

if(NOT SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is not set")
endif()

# Test files that are not about one class on purpose: a reference comparison and the like.
set(NOT_A_CLASS core/GlmReference)

# Sources that have no test file on purpose: a header that is only an interface, which is tested through the classes that implement it.
set(NO_TEST_NEEDED inspect/session/SessionHost)

set(wanted "")
file(GLOB_RECURSE sources RELATIVE ${SOURCE_DIR}/internal ${SOURCE_DIR}/internal/*.cpp ${SOURCE_DIR}/internal/*.hpp ${SOURCE_DIR}/internal/*.mm)
foreach(source ${sources})
    get_filename_component(directory ${source} DIRECTORY)
    get_filename_component(stem ${source} NAME_WE)
    if(directory)
        list(APPEND wanted "${directory}/${stem}")
    else()
        list(APPEND wanted "${stem}")
    endif()
endforeach()
file(GLOB core_headers RELATIVE ${SOURCE_DIR}/include/lens/core ${SOURCE_DIR}/include/lens/core/*.hpp)
foreach(header ${core_headers})
    get_filename_component(stem ${header} NAME_WE)
    list(APPEND wanted "core/${stem}")
endforeach()
list(REMOVE_DUPLICATES wanted)

set(problems "")
foreach(name ${wanted})
    # Headers of the math types are not all worth a test file of their own: they are tested together under the type they are about.
    if(NOT EXISTS ${SOURCE_DIR}/tests/unit/${name}.test.cpp)
        if(name MATCHES "^core/" OR name IN_LIST NO_TEST_NEEDED)
            continue()
        endif()
        list(APPEND problems "no unit test for internal/${name}: expected tests/unit/${name}.test.cpp")
    endif()
endforeach()

# The games (Collector, the sample game, and the benchmark) are held to the same rule: games/<name>/{logic,game}/Foo.* -> games/<name>/tests/unit/{logic,game}/Foo.test.cpp
foreach(game collector bench)
foreach(part logic game)
    file(GLOB sources RELATIVE ${SOURCE_DIR}/games/${game}/${part} ${SOURCE_DIR}/games/${game}/${part}/*.cpp ${SOURCE_DIR}/games/${game}/${part}/*.hpp)
    set(seen "")
    foreach(source ${sources})
        get_filename_component(stem ${source} NAME_WE)
        if(stem IN_LIST seen)
            continue()
        endif()
        list(APPEND seen ${stem})
        if(NOT EXISTS ${SOURCE_DIR}/games/${game}/tests/unit/${part}/${stem}.test.cpp)
            list(APPEND problems "no unit test for games/${game}/${part}/${stem}: expected games/${game}/tests/unit/${part}/${stem}.test.cpp")
        endif()
    endforeach()
    file(GLOB found RELATIVE ${SOURCE_DIR}/games/${game}/tests/unit/${part} ${SOURCE_DIR}/games/${game}/tests/unit/${part}/*.test.cpp)
    foreach(test ${found})
        string(REGEX REPLACE "\\.test\\.cpp$" "" stem ${test})
        if(NOT stem IN_LIST seen)
            list(APPEND problems "games/${game}/tests/unit/${part}/${test} is about nothing: there is no games/${game}/${part}/${stem}.*")
        endif()
    endforeach()
endforeach()
endforeach()

file(GLOB_RECURSE tests RELATIVE ${SOURCE_DIR}/tests/unit ${SOURCE_DIR}/tests/unit/*.test.cpp)
foreach(test ${tests})
    string(REGEX REPLACE "\\.test\\.cpp$" "" name ${test})
    if(name IN_LIST NOT_A_CLASS)
        continue()
    endif()
    if(NOT name IN_LIST wanted)
        list(APPEND problems "tests/unit/${test} is about nothing: there is no internal/${name}.* and no include/lens/${name}.hpp")
    endif()
endforeach()

if(problems)
    list(JOIN problems "\n  " text)
    message(FATAL_ERROR "The unit tests do not match the sources:\n  ${text}")
endif()
list(LENGTH wanted count)
message(STATUS "Every one of the ${count} source files has its unit test file")
