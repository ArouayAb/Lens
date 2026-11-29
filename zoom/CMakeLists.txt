# Zoom: the inspection tooling, as a module of its own (decision: Zoom as its own module).
#   server/  the engine-agnostic C++ server: the protocol, the method table, the session and the socket. It includes nothing of the engine (checked by cmake/CheckZoomIndependence.cmake): an
#            engine uses it through an adapter that implements its host interfaces (for Lens: internal/engine/zoom/Zoom*Adapter.*), and links it only when LENS_INSPECT is on.
#   tests/   the server's own tests, with no engine behind them.
# The client (TypeScript: a command line and the MCP adapter) goes in client/; it shares nothing but the protocol.
file(GLOB_RECURSE ZOOM_SERVER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/server/*.cpp)
add_library(zoom_server STATIC ${ZOOM_SERVER_SOURCES})
# The includes are written "zoom/server/<layer>/File.hpp", from the root of the repository.
target_include_directories(zoom_server PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(zoom_server PUBLIC nlohmann_json::nlohmann_json)
set_target_properties(zoom_server PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
lens_enable_warnings(zoom_server)

lens_add_test_suite(zoom_unit_tests "zoom unit" ROOT ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit LABEL unit zoom LIBS zoom_server INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/tests/support DEFINES ZOOM_PLANS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/plans")

# The client's tests (TypeScript, Node's own test runner): its type check and its tests, with the real engine (lens_hello) for the contract tests. Skipped, and said so, without node or before `mise run zoom:setup`.
find_program(LENS_NODE node)
add_test(NAME zoom_client_tests COMMAND ${CMAKE_COMMAND} -DCLIENT_DIR=${CMAKE_CURRENT_SOURCE_DIR}/client -DNODE=${LENS_NODE} -DHELLO=$<TARGET_FILE:lens_hello> -P ${CMAKE_SOURCE_DIR}/cmake/RunZoomClientTests.cmake)
set_tests_properties(zoom_client_tests PROPERTIES LABELS "zoom;e2e" SKIP_REGULAR_EXPRESSION "zoom client: not run")
