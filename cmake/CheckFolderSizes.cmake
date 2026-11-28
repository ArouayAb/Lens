# Folders are layers (decision #179, loosened by the owner on 2026-11-28: only where it makes sense). A folder with more than the limit below has to be looked at: either it is split into layers, or it is on
# cmake/structure_exceptions.txt with the reason it is better flat. That is all this check asks. It is a run as a CTest test (see tests/CMakeLists.txt):
#   cmake -DSOURCE_DIR=<repository> [-DEXCEPTIONS=<file>] -P cmake/CheckFolderSizes.cmake
# It counts the source files (.cpp .hpp .mm .h) directly in each folder under internal/, include/lens/, tests/ and zoom/.
# The exceptions file has one line for each folder: "<folder> | <reason>", with # for notes. A line with no reason fails. A line for a folder that is under the limit or gone does no harm.
cmake_minimum_required(VERSION 3.25)

set(LENS_FOLDER_LIMIT 15) # the one constant

if(NOT SOURCE_DIR)
    message(FATAL_ERROR "SOURCE_DIR is not set")
endif()
if(NOT EXCEPTIONS)
    set(EXCEPTIONS ${SOURCE_DIR}/cmake/structure_exceptions.txt)
endif()

# How many files each folder holds.
set(folders "")
foreach(root internal include/lens tests zoom)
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

# The exceptions, each with its reason.
set(excepted "")
set(problems "")
if(EXISTS ${EXCEPTIONS})
    file(STRINGS ${EXCEPTIONS} lines)
    foreach(line ${lines})
        string(STRIP "${line}" line)
        if(line STREQUAL "" OR line MATCHES "^#")
            continue()
        endif()
        if(line MATCHES "^([^ |]+) *\\| *(.+)$")
            list(APPEND excepted ${CMAKE_MATCH_1})
        elseif(line MATCHES "^([^ |]+)")
            list(APPEND problems "${EXCEPTIONS}: the line for ${CMAKE_MATCH_1} has no reason: write '<folder> | <why it is better flat>'")
        else()
            list(APPEND problems "${EXCEPTIONS}: cannot read the line '${line}' (expected: <folder> | <reason>)")
        endif()
    endforeach()
endif()

foreach(folder ${folders})
    string(REPLACE "/" "__" key "${folder}")
    if(count__${key} GREATER ${LENS_FOLDER_LIMIT} AND NOT folder IN_LIST excepted)
        list(APPEND problems "${folder} has ${count__${key}} files, over ${LENS_FOLDER_LIMIT}: split it into layers where that makes sense (see docs/conventions.md), or add '${folder} | <why it is better flat>' to cmake/structure_exceptions.txt")
    endif()
endforeach()

if(problems)
    list(JOIN problems "\n    " text)
    message(FATAL_ERROR "The folders do not follow the structure rule (folders are layers, where it makes sense):\n\n    ${text}\n")
endif()
