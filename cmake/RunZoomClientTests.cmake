# Runs the tests of the Zoom client (TypeScript): the type check and the tests, with the real engine for the contract tests. Run as a CTest test (see zoom/CMakeLists.txt):
#   cmake -DCLIENT_DIR=<zoom/client> -DNODE=<node> -DHELLO=<lens_hello> -P cmake/RunZoomClientTests.cmake
# Without node, or before `mise run zoom:setup` has installed the packages, it says so and the test is reported as skipped (not as passed).
if(NOT NODE OR NOT EXISTS ${NODE})
    message(STATUS "zoom client: not run, node is not installed")
    return()
endif()
if(NOT EXISTS ${CLIENT_DIR}/node_modules)
    message(STATUS "zoom client: not run, its packages are not installed (run: mise run zoom:setup)")
    return()
endif()
execute_process(COMMAND ${NODE} node_modules/typescript/bin/tsc --noEmit WORKING_DIRECTORY ${CLIENT_DIR} RESULT_VARIABLE typecheck)
if(NOT typecheck EQUAL 0)
    message(FATAL_ERROR "zoom client: the type check failed")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E env LENS_HELLO_EXE=${HELLO} ${NODE} --test --test-reporter=spec "tests/**/*.test.ts" WORKING_DIRECTORY ${CLIENT_DIR} RESULT_VARIABLE tests)
if(NOT tests EQUAL 0)
    message(FATAL_ERROR "zoom client: the tests failed")
endif()
