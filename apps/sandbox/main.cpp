#include <cstdlib>
#include <iostream>
#include <lens/engine/Application.hpp>

int main()
{
    try {
        Lens::Engine::Application application;
        application.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
