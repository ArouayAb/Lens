# The benchmark: a Lens game that pushes the engine to its limits and scores it. It uses Lens only through its public headers and the shared library, like Collector.

# The numbers: the choices of the command line, the route of the camera, the scores, the statistics and the results. No engine, no graphics.
add_library(bench_logic STATIC
    logic/BuildPlan.cpp
    logic/LoadingLayout.cpp
    logic/CameraCheck.cpp
    logic/CameraPath.cpp
    logic/FloatingCheck.cpp
    logic/Geometry.cpp
    logic/Lightning.cpp
    logic/Options.cpp
    logic/References.cpp
    logic/Results.cpp
    logic/Routes.cpp
    logic/Scatter.cpp
    logic/StackPlan.cpp
    logic/Scoring.cpp
    logic/Statistics.cpp
    logic/StressRamp.cpp
    logic/Waves.cpp)
target_include_directories(bench_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/logic)
target_link_libraries(bench_logic PUBLIC lens_headers)
lens_enable_warnings(bench_logic)

# Everything that talks to the engine: the runner, the presets and the scenes.
add_library(bench_game STATIC
    game/Avalanche.cpp
    game/BenchGame.cpp
    game/LoadingScreen.cpp
    game/Docks.cpp
    game/Kit.cpp
    game/ModelBounds.cpp
    game/Patrol.cpp
    game/Presets.cpp
    game/Scenes.cpp
    game/Street.cpp
    game/Weather.cpp
    game/Water.cpp)
target_include_directories(bench_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/game)
target_link_libraries(bench_game PUBLIC bench_logic Lens::lens)
lens_enable_warnings(bench_game)

lens_add_game(lens_bench SOURCES entry.cpp PROJECT lens.json LIBRARIES bench_game)
lens_enable_warnings(lens_bench)

lens_add_test_suite(bench_unit_tests "bench unit" LABEL unit
    ROOT ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit
    LIBS bench_game
    INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/tests/support)
