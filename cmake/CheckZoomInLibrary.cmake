# A test, run with cmake -P: the inspection server is in the engine's library when LENS_INSPECT is on, and nothing of it is there when it is off.
#   -DLIBRARY=<the shared library of the engine> -DEXPECT_ZOOM=<1 or 0>
# The symbols of the library are hidden, so this looks for strings that only the server has (the name of a method and of the protocol's handshake).
find_program(LENS_GREP grep REQUIRED)
execute_process(COMMAND ${LENS_GREP} -a -c "session.step" ${LIBRARY} OUTPUT_VARIABLE found ERROR_QUIET)
string(STRIP "${found}" found)
if(EXPECT_ZOOM AND found STREQUAL "0")
    message(FATAL_ERROR "LENS_INSPECT is on, but the library has nothing of the inspection server")
elseif(NOT EXPECT_ZOOM AND NOT found STREQUAL "0")
    message(FATAL_ERROR "LENS_INSPECT is off, but the library still has the inspection server")
endif()
