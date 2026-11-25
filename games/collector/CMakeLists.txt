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
    game/SettingsKeys.cpp
    game/World.cpp)
target_include_directories(collector_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(collector_game PUBLIC collector_logic Lens::lens)
lens_enable_warnings(collector_game)

# Where the game's pictures are. A game that ships would put them next to its executable; this is a sample, so it
# points into the source folder.
set(COLLECTOR_ASSET_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets)

add_executable(lens_collector main.cpp)
target_link_libraries(lens_collector PRIVATE collector_game)
target_compile_definitions(lens_collector PRIVATE COLLECTOR_ASSET_DIR="${COLLECTOR_ASSET_DIR}")
lens_enable_warnings(lens_collector)

# Tests: one file per class, in the folders of logic/ and game/ (see tests/CMakeLists.txt for how the layers are built). The logic needs
# nothing but numbers; the game is checked against a headless engine on the null backend (no GPU, no window).
lens_add_test_suite(collector_unit_tests "collector unit" LABEL unit
    ROOT ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit
    LIBS collector_game
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/tests/support
    DEFINES COLLECTOR_ASSET_DIR="${COLLECTOR_ASSET_DIR}")

# The whole program, headless, for a few seconds of game time.
add_test(NAME collector_smoke COMMAND lens_collector --headless --backend null --frames 120)
