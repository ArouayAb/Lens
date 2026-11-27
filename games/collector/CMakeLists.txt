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
    game/CollectorGame.cpp
    game/Controls.cpp
    game/Round.cpp
    game/Palette.cpp
    game/Preload.cpp
    game/SettingsKeys.cpp
    game/Sounds.cpp
    game/World.cpp)
target_include_directories(collector_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(collector_game PUBLIC collector_logic Lens::lens)
lens_enable_warnings(collector_game)

# Where the game's pictures are. A game that ships would put them next to its executable; this is a sample, so it
# points into the source folder (the tests need the path; the program finds them from lens.json).
set(COLLECTOR_ASSET_DIR ${CMAKE_CURRENT_SOURCE_DIR}/assets)

# The program: no main of its own. entry.cpp makes the engine find the game (LENS_GAME), lens.json is its project file, and the engine runs it.
lens_add_game(lens_collector SOURCES entry.cpp PROJECT lens.json LIBRARIES collector_game)
lens_enable_warnings(lens_collector)

# Tests: one file per class, in the folders of logic/ and game/ (see tests/CMakeLists.txt for how the layers are built). The logic needs
# nothing but numbers; the game is checked against a headless engine on the null backend (no GPU, no window).
lens_add_test_suite(collector_unit_tests "collector unit" LABEL unit
    ROOT ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit
    LIBS collector_game
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/tests/support
    DEFINES COLLECTOR_ASSET_DIR="${COLLECTOR_ASSET_DIR}")
