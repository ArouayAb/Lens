#include <cstdlib>
#include <iostream>
#include "Engine.hpp"

int main()
{
    try {
        Lens::Engine engine;
        engine.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}