# A test, run with cmake -P: the inspection server (namespace Lens::Internal::Inspect) is in the library when LENS_INSPECT is on, and nothing of it is there when it is off.
#   -DLIBRARY=<the static library of the engine> -DEXPECT_INSPECT=<1 or 0>
find_program(LENS_NM nm REQUIRED)
execute_process(COMMAND ${LENS_NM} -g ${LIBRARY} OUTPUT_VARIABLE symbols RESULT_VARIABLE status ERROR_QUIET)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "nm could not read ${LIBRARY}")
endif()
string(FIND "${symbols}" "Internal7Inspect" found)
if(EXPECT_INSPECT AND found EQUAL -1)
    message(FATAL_ERROR "LENS_INSPECT is on, but the library has no symbol of the inspection server")
elseif(NOT EXPECT_INSPECT AND NOT found EQUAL -1)
    message(FATAL_ERROR "LENS_INSPECT is off, but the library still has symbols of the inspection server")
endif()
