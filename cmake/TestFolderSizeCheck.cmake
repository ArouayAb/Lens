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
    execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${root} -DALLOWLIST=${root}/list.txt -P ${SOURCE_DIR}/cmake/CheckFolderSizes.cmake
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
expect("16 files, not listed, fail" "" FALSE "internal/a has 16 files, over the limit of 15.*split it into layers")

# 2. the list: an exact line passes
add_files(${WORK_DIR}/case3 internal/a 16)
expect("a listed folder with its count passes" "# a note\n\ninternal/a 16\n" TRUE "")
# 3. it grew
add_files(${WORK_DIR}/case4 internal/a 17)
expect("a listed folder that grew fails" "internal/a 16\n" FALSE "internal/a has 17 files, more than the 16 on the allow-list: it grew")
# 4. it shrank but is still over: the line must be lowered
add_files(${WORK_DIR}/case5 internal/a 16)
expect("a listed folder that shrank must be lowered" "internal/a 20\n" FALSE "lower the line .* to 16")
# 5. it is within the limit: the line is stale
add_files(${WORK_DIR}/case6 internal/a 15)
expect("a listed folder within the limit is a stale line" "internal/a 16\n" FALSE "within the limit of 15: remove its line")
# 6. it is gone
add_files(${WORK_DIR}/case7 internal/b 3)
expect("a listed folder that is gone is a stale line" "internal/a 16\n" FALSE "not there any more")
# 7. a line that cannot be read
add_files(${WORK_DIR}/case8 internal/a 3)
expect("a line that cannot be read fails" "internal/a sixteen\n" FALSE "cannot read the line")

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

# 9. writing the list from the code makes a list that the check accepts
add_files(${WORK_DIR}/case14 internal/a 18)
add_files(${WORK_DIR}/case14 tests/unit/y 17 .hpp)
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${WORK_DIR}/case14 -DALLOWLIST=${WORK_DIR}/case14/list.txt -DWRITE_ALLOWLIST=ON -P ${SOURCE_DIR}/cmake/CheckFolderSizes.cmake RESULT_VARIABLE written OUTPUT_QUIET ERROR_QUIET)
file(READ ${WORK_DIR}/case14/list.txt written_text)
if(NOT written EQUAL 0 OR NOT written_text MATCHES "internal/a 18\n" OR NOT written_text MATCHES "tests/unit/y 17\n")
    set(failures "${failures}\n  writing the list did not give the lines expected:\n${written_text}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${WORK_DIR}/case14 -DALLOWLIST=${WORK_DIR}/case14/list.txt -P ${SOURCE_DIR}/cmake/CheckFolderSizes.cmake RESULT_VARIABLE accepted OUTPUT_QUIET ERROR_QUIET)
if(NOT accepted EQUAL 0)
    set(failures "${failures}\n  the list that was written is not accepted by the check")
endif()

file(REMOVE_RECURSE ${WORK_DIR})
if(failures)
    message(FATAL_ERROR "The structure check does not behave:${failures}")
endif()
