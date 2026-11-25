# Fails if the shared library exports anything besides the public entry points.
# Run as a script:  cmake -DLIBRARY=<path to the library> -P CheckExports.cmake
#
# The public entry points are the functions marked LENS_API in include/lens/. Everything else (GLFW, EnTT, Vulkan, the
# engine's own classes) must stay hidden; see "The public API" in the README.

set(allowed createEngine version lastError loadSettings saveSettings registerEntityType runApplication registerGameType)

if(APPLE)
    execute_process(COMMAND nm -gU "${LIBRARY}" OUTPUT_VARIABLE symbols RESULT_VARIABLE status)
elseif(UNIX)
    execute_process(COMMAND nm -D --defined-only "${LIBRARY}" OUTPUT_VARIABLE symbols RESULT_VARIABLE status)
else()
    # Windows: dumpbin lists the exports of a DLL. Not verified yet (see docs/poc-decisions.md).
    execute_process(COMMAND dumpbin /exports "${LIBRARY}" OUTPUT_VARIABLE symbols RESULT_VARIABLE status)
endif()
if(NOT status EQUAL 0)
    message(FATAL_ERROR "Could not list the symbols of ${LIBRARY}")
endif()

string(REPLACE "\n" ";" lines "${symbols}")
set(unexpected "")
set(found 0)
foreach(line IN LISTS lines)
    # Defined code symbols: "<address> T <name>" on macOS and Linux.
    set(name "")
    if(line MATCHES " [TtDdBbRrSs] (_?_Z[A-Za-z0-9_]*)$")
        set(name "${CMAKE_MATCH_1}")
    elseif(line MATCHES "^ +[0-9]+ +[0-9A-F]+ +[0-9A-F]+ +(\\?[^ ]+)")
        set(name "${CMAKE_MATCH_1}") # dumpbin
    endif()
    if(NOT name STREQUAL "")
        set(ok FALSE)
        foreach(entry IN LISTS allowed)
            if(name MATCHES "N4Lens[0-9]+${entry}" OR name MATCHES "Lens@@.*${entry}" OR name MATCHES "${entry}@Lens")
                set(ok TRUE)
                math(EXPR found "${found} + 1")
            endif()
        endforeach()
        if(NOT ok)
            list(APPEND unexpected "${name}")
        endif()
    endif()
endforeach()

list(LENGTH allowed expected)
if(unexpected)
    string(REPLACE ";" "\n  " shown "${unexpected}")
    message(FATAL_ERROR "The library exports symbols that are not part of the public API:\n  ${shown}")
endif()
if(NOT found EQUAL expected)
    message(FATAL_ERROR "Expected ${expected} public entry points (${allowed}) but found ${found}")
endif()
message(STATUS "Exports are exactly the ${expected} public entry points")
