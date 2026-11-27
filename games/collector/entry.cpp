// What makes Collector a Lens program: the engine finds the game by this line, and runs it (there is no main; see lens.json and the CMake file).
#include <lens/lens.hpp>
#include "game/CollectorGame.hpp"

LENS_GAME(Collector::CollectorGame);
