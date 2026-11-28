# A test of the structure check itself, run with cmake -P: it builds small trees of files in a temporary folder and runs cmake/CheckFolderSizes.cmake on them, to see that the check fails when it must and passes
# when it must. Run as a CTest test (see tests/CMakeLists.txt): cmake -DSOURCE_DIR=<repository> -DWORK_DIR=<an empty scratch folder> -P cmake/TestFolderSizeCheck.cmake
cmake_minimum_required(VERSION 3.25)

if(NOT SOURCE_DIR OR NOT WORK_DIR)
    message(FATAL_ERROR "SOURCE_DIR and WORK_DIR are needed")
endif()

set(failures "")
set(case_number 0)

# A tree with `count` files in `folder` (under the root of the case), `.cpp` unless told another extension.
function(add_files root folder count)
    set(extension ".cpp")
    if(ARGC GREATER 3)
        set(extension ${ARGV3})
    endif()
    file(MAKE_DIRECTORY ${root}/${folder})
    foreach(i RANGE 1 ${count})
        file(WRITE ${root}/${folder}/File${i}${extension} "")
    endforeach()
endfunction()

# Runs the check on a tree and on an allow-list text; expects it to pass or fail, and for a failure that the message has `expected_text`.
function(expect description allowlist expect_pass expected_text)
    math(EXPR n "${case_number} + 1")
    set(case_number ${n} PARENT_SCOPE)
    set(root ${WORK_DIR}/case${n})
    # the tree was made by the caller in ${root}; the allow-list is written here
    file(WRITE ${root}/list.txt "${allowlist}")
    execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${root} -DEXCEPTIONS=${root}/list.txt -P ${SOURCE_DIR}/cmake/CheckFolderSizes.cmake
        RESULT_VARIABLE result ERROR_VARIABLE message OUTPUT_VARIABLE message_out)
    set(message "${message}${message_out}")
    set(ok TRUE)
    if(expect_pass AND NOT result EQUAL 0)
        set(ok FALSE)
    elseif(NOT expect_pass AND result EQUAL 0)
        set(ok FALSE)
    elseif(NOT expect_pass AND NOT "${expected_text}" STREQUAL "" AND NOT message MATCHES "${expected_text}")
        set(ok FALSE)
    endif()
    if(NOT ok)
        set(failures "${failures}\n  ${description}: expected ${expect_pass}, got result ${result} and message:\n${message}" PARENT_SCOPE)
    endif()
endfunction()

file(REMOVE_RECURSE ${WORK_DIR})
file(MAKE_DIRECTORY ${WORK_DIR})

# 1. a folder of exactly the limit passes, a folder one over fails and names itself and what to do
add_files(${WORK_DIR}/case1 internal/a 15)
expect("15 files pass" "" TRUE "")
add_files(${WORK_DIR}/case2 internal/a 16)
expect("16 files, not listed, fail" "" FALSE "internal/a has 16 files, over 15.*split it into layers")

# 2. a folder over the limit is fine when it is on the list with a reason, and it may grow: the reason is what matters
add_files(${WORK_DIR}/case3 internal/a 16)
expect("a listed folder with a reason passes" "# a note\n\ninternal/a | the public headers: their paths are the API\n" TRUE "")
add_files(${WORK_DIR}/case4 internal/a 40)
expect("a listed folder is not held to its count" "internal/a | one responsibility, easier flat\n" TRUE "")
# 3. a line with no reason, or one that cannot be read, fails
add_files(${WORK_DIR}/case5 internal/a 16)
expect("a line with no reason fails and says what to write" "internal/a\n" FALSE "the line for internal/a has no reason")
add_files(${WORK_DIR}/case6 internal/a 16)
expect("a line with an empty reason fails" "internal/a |   \n" FALSE "has no reason|cannot read")
add_files(${WORK_DIR}/case7 internal/a 3)
expect("a line that cannot be read fails" "||| nothing\n" FALSE "cannot read the line")
# 4. a line for a folder that is under the limit or gone does no harm
add_files(${WORK_DIR}/case8 internal/b 3)
expect("a line for a folder that is gone or small is harmless" "internal/a | was big\ninternal/b | small now\n" TRUE "")

# 8. what is counted: only source files, only the files in the folder itself, and all three roots
add_files(${WORK_DIR}/case9 internal/a 15)
add_files(${WORK_DIR}/case9 internal/a 5 .txt)
add_files(${WORK_DIR}/case9 internal/a/b 15)
expect("other files and sub-folders do not count" "" TRUE "")
add_files(${WORK_DIR}/case10 internal/a 8 .cpp)
add_files(${WORK_DIR}/case10 internal/a 8 .hpp)
expect("headers and sources both count" "" FALSE "internal/a has 16 files")
add_files(${WORK_DIR}/case11 tests/unit/x 16 .cpp)
expect("tests are counted" "" FALSE "tests/unit/x has 16 files")
add_files(${WORK_DIR}/case12 include/lens 16 .hpp)
expect("the public headers are counted" "" FALSE "include/lens has 16 files")
add_files(${WORK_DIR}/case13 other/thing 40)
expect("folders outside the roots are not counted" "" TRUE "")

file(REMOVE_RECURSE ${WORK_DIR})
if(failures)
    message(FATAL_ERROR "The structure check does not behave:${failures}")
endif()
