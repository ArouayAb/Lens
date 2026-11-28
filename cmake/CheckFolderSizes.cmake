# Folders are layers (decision #179): no folder holds more than the limit below. A check, run as a CTest test (see tests/CMakeLists.txt):
#   cmake -DSOURCE_DIR=<repository> [-DALLOWLIST=<file>] -P cmake/CheckFolderSizes.cmake
# It counts the source files (.cpp .hpp .mm .h) directly in each folder under internal/, include/lens/ and tests/.
#
# A folder over the limit must be on the allow-list (cmake/structure_allowlist.txt: "<folder> <count>", one a line, # for notes) with its count as it is now. The list only shrinks:
#   * a folder over the limit that is not on the list fails (do not add to a flat folder: put the new files in a layer folder);
#   * a listed folder that has more files than listed fails (it grew);
#   * a listed folder that has fewer files, or is under the limit, or is gone, fails until its line is lowered or removed (so the list cannot go stale).
# To write the list from the code as it is (only to start, or after a move that shrank folders): cmake -DSOURCE_DIR=<repository> -DWRITE_ALLOWLIST=ON -P cmake/CheckFolderSizes.cmake
cmake_minimum_required(VERSION 3.25)

set(LENS_FOLDER_LIMIT 15) # the one constant

if(NOT SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is not set")
endif()
if(NOT ALLOWLIST)
    set(ALLOWLIST ${SOURCE_DIR}/cmake/structure_allowlist.txt)
endif()

# How many files each folder holds.
set(folders "")
foreach(root internal include/lens tests)
    file(GLOB_RECURSE files RELATIVE ${SOURCE_DIR} ${SOURCE_DIR}/${root}/*.cpp ${SOURCE_DIR}/${root}/*.hpp ${SOURCE_DIR}/${root}/*.mm ${SOURCE_DIR}/${root}/*.h)
    foreach(file ${files})
        get_filename_component(folder ${file} DIRECTORY)
        string(REPLACE "/" "__" key "${folder}")
        if(NOT DEFINED count__${key})
            set(count__${key} 0)
            list(APPEND folders ${folder})
        endif()
        math(EXPR count__${key} "${count__${key}} + 1")
    endforeach()
endforeach()
list(SORT folders)

if(WRITE_ALLOWLIST)
    set(text "# Folders over the limit of ${LENS_FOLDER_LIMIT} files that are still flat, and how many files each has. This list only shrinks (see cmake/CheckFolderSizes.cmake): never add a line by hand.\n")
    foreach(folder ${folders})
        string(REPLACE "/" "__" key "${folder}")
        if(count__${key} GREATER ${LENS_FOLDER_LIMIT})
            string(APPEND text "${folder} ${count__${key}}\n")
        endif()
    endforeach()
    file(WRITE ${ALLOWLIST} "${text}")
    message(STATUS "wrote ${ALLOWLIST}")
    return()
endif()

# The allow-list.
set(listed "")
if(EXISTS ${ALLOWLIST})
    file(STRINGS ${ALLOWLIST} lines)
    foreach(line ${lines})
        string(STRIP "${line}" line)
        if(line STREQUAL "" OR line MATCHES "^#")
            continue()
        endif()
        if(NOT line MATCHES "^([^ ]+) +([0-9]+)$")
            message(FATAL_ERROR "${ALLOWLIST}: cannot read the line '${line}' (expected: <folder> <count>)")
        endif()
        set(folder ${CMAKE_MATCH_1})
        string(REPLACE "/" "__" key "${folder}")
        set(allowed__${key} ${CMAKE_MATCH_2})
        list(APPEND listed ${folder})
    endforeach()
endif()

set(problems "")
foreach(folder ${folders})
    string(REPLACE "/" "__" key "${folder}")
    set(count ${count__${key}})
    if(count GREATER ${LENS_FOLDER_LIMIT})
        if(NOT folder IN_LIST listed)
            list(APPEND problems "${folder} has ${count} files, over the limit of ${LENS_FOLDER_LIMIT}, and is not on the allow-list: split it into layers (see docs/conventions.md), do not add to a flat folder")
        elseif(count GREATER ${allowed__${key}})
            list(APPEND problems "${folder} has ${count} files, more than the ${allowed__${key}} on the allow-list: it grew; put new files in a layer folder")
        elseif(count LESS ${allowed__${key}})
            list(APPEND problems "${folder} has ${count} files, fewer than the ${allowed__${key}} on the allow-list: lower the line in cmake/structure_allowlist.txt to ${count}")
        endif()
    endif()
endforeach()
foreach(folder ${listed})
    string(REPLACE "/" "__" key "${folder}")
    if(NOT DEFINED count__${key})
        list(APPEND problems "${folder} is on the allow-list but is not there any more: remove its line from cmake/structure_allowlist.txt")
    elseif(NOT count__${key} GREATER ${LENS_FOLDER_LIMIT})
        list(APPEND problems "${folder} is on the allow-list but has ${count__${key}} files, within the limit of ${LENS_FOLDER_LIMIT}: remove its line from cmake/structure_allowlist.txt")
    endif()
endforeach()

if(problems)
    list(JOIN problems "\n    " text)
    message(FATAL_ERROR "The folders do not follow the structure rule (folders are layers):\n\n    ${text}\n")
endif()
