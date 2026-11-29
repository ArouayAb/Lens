# The test executables, one per layer (see cmake/LensTesting.cmake for how they are made).

# The tests that drive an engine through the inspection server are built only when the server is (the release preset leaves it out). The server's own tests are in zoom/tests.
set(LENS_INSPECT_EXCLUDE "")
if(NOT LENS_INSPECT)
    set(LENS_INSPECT_EXCLUDE inspect)
endif()
lens_add_test_suite(lens_unit_tests unit ROOT unit LIBS lens_internal glm::glm)
lens_add_test_suite(lens_integration_tests integration ROOT integration EXCLUDE ${LENS_INSPECT_EXCLUDE} LIBS lens_internal INCLUDES ${CMAKE_SOURCE_DIR}/zoom/tests/support)
lens_add_test_suite(lens_api_tests api ROOT api LIBS Lens::lens)

# Every public header must compile on its own (one that only works after another header was included is a bug).
# The core headers must also need nothing but the standard library. Each header is compiled in a file of its own
# that sees only include/ : a header that pulls in GLM, EnTT, GLFW or a graphics API fails to build here.
file(GLOB_RECURSE LENS_PUBLIC_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/include/lens/*.hpp")
set(LENS_HEADER_CHECKS "")
foreach(header ${LENS_PUBLIC_HEADERS})
    file(RELATIVE_PATH relative ${CMAKE_SOURCE_DIR}/include ${header})
    string(REPLACE "/" "_" check_name ${relative})
    set(check_file ${CMAKE_CURRENT_BINARY_DIR}/header_checks/check_${check_name}.cpp)
    file(GENERATE OUTPUT ${check_file} CONTENT "#include <${relative}>\n")
    list(APPEND LENS_HEADER_CHECKS ${check_file})
endforeach()
add_library(lens_header_checks OBJECT ${LENS_HEADER_CHECKS})
set_source_files_properties(${LENS_HEADER_CHECKS} PROPERTIES GENERATED TRUE)
target_link_libraries(lens_header_checks PRIVATE lens_headers)
lens_enable_warnings(lens_header_checks)

# Every class has a unit test file at the same place as its source, and every unit test file belongs to a source.
add_test(NAME test_files_match_sources COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckTestFiles.cmake)
set_tests_properties(test_files_match_sources PROPERTIES LABELS checks)

# A test name must not hold a semicolon: ctest splits it in two and neither can be run.
find_program(LENS_PYTHON python3)
if(LENS_PYTHON)
    add_test(NAME verify_script_works COMMAND ${LENS_PYTHON} ${CMAKE_SOURCE_DIR}/tools/test_verify.py)
    set_tests_properties(verify_script_works PROPERTIES LABELS checks)
    add_test(NAME map_script_works COMMAND ${LENS_PYTHON} ${CMAKE_SOURCE_DIR}/tools/test_codemap.py)
    set_tests_properties(map_script_works PROPERTIES LABELS checks)
    add_test(NAME check_script_works COMMAND ${LENS_PYTHON} ${CMAKE_SOURCE_DIR}/tools/test_check.py)
    set_tests_properties(check_script_works PROPERTIES LABELS checks)
endif()
add_test(NAME test_names_have_no_semicolon COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckTestNames.cmake)
set_tests_properties(test_names_have_no_semicolon PROPERTIES LABELS checks)

# The inspection server is in the engine's library when LENS_INSPECT is on and nowhere in it when it is off (a check of the shared library: its symbols are hidden, so it looks for the server's own strings).
add_test(NAME zoom_in_library_matches_option COMMAND ${CMAKE_COMMAND} -DLIBRARY=$<TARGET_FILE:lens> -DEXPECT_ZOOM=${LENS_INSPECT} -P ${CMAKE_SOURCE_DIR}/cmake/CheckZoomInLibrary.cmake)
# Zoom is engine-agnostic: nothing under zoom/ includes the engine (and a test of that check).
add_test(NAME zoom_is_independent COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckZoomIndependence.cmake)
add_test(NAME zoom_check_works COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/zoom_check_work -P ${CMAKE_SOURCE_DIR}/cmake/TestZoomIndependenceCheck.cmake)
set_tests_properties(zoom_in_library_matches_option zoom_is_independent zoom_check_works PROPERTIES LABELS checks)

# Folders are layers (decision #179): no folder over the limit unless it is on the allow-list of folders still to be split, which only shrinks. And a test of that check itself.
add_test(NAME folders_are_layers COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckFolderSizes.cmake)
add_test(NAME folder_check_works COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/folder_check_work -P ${CMAKE_SOURCE_DIR}/cmake/TestFolderSizeCheck.cmake)
add_test(NAME layers_are_one_way COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/CheckLayerOrder.cmake)
add_test(NAME layer_check_works COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/layer_check_work -P ${CMAKE_SOURCE_DIR}/cmake/TestLayerOrderCheck.cmake)
set_tests_properties(folders_are_layers folder_check_works layers_are_one_way layer_check_works PROPERTIES LABELS checks)

# The programs that are built, run as a user would run them (see e2e/CMakeLists.txt).
add_subdirectory(e2e)

