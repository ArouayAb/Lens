# Collector: a small game that uses Lens only through its public headers and the shared library.

# The rules, the level generator and the collision math. No engine, no graphics: plain C++ that only needs the
# header-only math types, so it can be tested with nothing but numbers.
add_library(collector_logic STATIC
    logic/Hud.cpp
    logic/Level.cpp
    logic/Rules.cpp)
target_include_directories(collector_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/logic)
target_link_libraries(collector_logic PUBLIC lens_headers)
lens_enable_warnings(collector_logic)

# Everything that talks to the engine: palette, scripts, the world of entities and the game loop.
add_library(collector_game STATIC
    game/Behaviours.cpp
    game/Game.cpp
    game/Palette.cpp
    game/World.cpp)
target_include_directories(collector_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(collector_game PUBLIC collector_logic Lens::lens)
lens_enable_warnings(collector_game)

add_executable(lens_collector main.cpp)
target_link_libraries(lens_collector PRIVATE collector_game)
lens_enable_warnings(lens_collector)

# Tests: the logic with plain numbers, then the game against a headless engine on the null backend (no GPU, no window).
add_executable(collector_tests tests/collector_tests.cpp)
target_link_libraries(collector_tests PRIVATE collector_game doctest::doctest)
lens_enable_warnings(collector_tests)
add_test(NAME collector_tests COMMAND collector_tests)

# The whole program, headless, for a few seconds of game time.
add_test(NAME collector_smoke COMMAND lens_collector --headless --backend null --frames 120)
