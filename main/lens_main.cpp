// The main() of every game that does not write its own: the engine runs the program. Link it with `Lens::main` (see docs/entities.md).
#include <lens/app/Application.hpp>

int main(int argc, char** argv)
{
    return Lens::runApplication(argc, argv);
}
