# Which lines of internal/ do the tests run? Run by the `coverage` target (see CMakeLists.txt) in a build made with -DLENS_COVERAGE=ON:
#   cmake --build --preset coverage --target coverage                          (the unit tests)
#   cmake --preset coverage -DLENS_COVERAGE_LAYERS="unit;integration;api" && cmake --build --preset coverage --target coverage
# Runs the tests of the layers with clang's profiling on, merges the profiles, prints a table (file, lines, covered, percent) and writes an HTML
# report to <build>/html/index.html. Uses llvm-profdata and llvm-cov (on macOS the ones of the Xcode command line tools).
foreach(variable BUILD_DIR SOURCE_DIR CTEST_COMMAND LAYERS)
    if(NOT ${variable})
        message(FATAL_ERROR "${variable} is not set")
    endif()
endforeach()

# The two LLVM tools: next to the compiler, on the path, or through xcrun on macOS.
function(find_llvm_tool variable name)
    find_program(${variable} NAMES ${name})
    if(NOT ${variable})
        execute_process(COMMAND xcrun --find ${name} OUTPUT_VARIABLE found OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE status)
        if(status EQUAL 0 AND found)
            set(${variable} ${found} CACHE FILEPATH "" FORCE)
        endif()
    endif()
    if(NOT ${variable})
        message(FATAL_ERROR "${name} was not found (install LLVM, or Xcode's command line tools)")
    endif()
endfunction()
find_llvm_tool(LLVM_PROFDATA llvm-profdata)
find_llvm_tool(LLVM_COV llvm-cov)

set(profiles ${BUILD_DIR}/prof)
file(REMOVE_RECURSE ${profiles})
file(MAKE_DIRECTORY ${profiles})

string(REPLACE ";" "|" label_regex "${LAYERS}")
set(ENV{LLVM_PROFILE_FILE} "${profiles}/%p-%m.profraw")
execute_process(COMMAND ${CTEST_COMMAND} --test-dir ${BUILD_DIR} -L "^(${label_regex})$" -j8 --output-on-failure
                OUTPUT_QUIET RESULT_VARIABLE tests_result)
if(NOT tests_result EQUAL 0)
    message(WARNING "some tests failed; the report below is incomplete")
endif()

file(GLOB raw_profiles ${profiles}/*.profraw)
execute_process(COMMAND ${LLVM_PROFDATA} merge -sparse ${raw_profiles} -o ${profiles}/all.profdata COMMAND_ERROR_IS_FATAL ANY)

set(objects "")
foreach(layer ${LAYERS})
    if(NOT layer MATCHES "^(unit|integration|api)$")
        message(FATAL_ERROR "unknown layer '${layer}' (unit, integration or api)")
    endif()
    list(APPEND objects ${BUILD_DIR}/tests/lens_${layer}_tests)
endforeach()
list(GET objects 0 first_object)
list(REMOVE_AT objects 0)
set(arguments ${first_object})
foreach(object ${objects})
    list(APPEND arguments -object ${object})
endforeach()
set(ignore "(_deps|/tests/|/usr/|generated)")

execute_process(COMMAND ${LLVM_COV} report ${arguments} -instr-profile=${profiles}/all.profdata -ignore-filename-regex=${ignore} -show-functions=false
                OUTPUT_VARIABLE report COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "${SOURCE_DIR}/" "" report "${report}")
string(REPLACE "\n" ";" lines "${report}")
set(index 0)
foreach(line IN LISTS lines)
    if(index LESS 2 OR line MATCHES "internal/|include/|TOTAL|Filename")
        message(NOTICE "${line}")
    endif()
    math(EXPR index "${index} + 1")
endforeach()

execute_process(COMMAND ${LLVM_COV} show ${arguments} -instr-profile=${profiles}/all.profdata -ignore-filename-regex=${ignore}
                        -format=html -output-dir=${BUILD_DIR}/html OUTPUT_QUIET ERROR_QUIET)
message(NOTICE "HTML report: ${BUILD_DIR}/html/index.html")
