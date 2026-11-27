cmake_minimum_required(VERSION 3.25)
project(coindash CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Lens REQUIRED)

# No main(): the engine runs the program. The files with LENS_ENTITY and LENS_GAME are sources of the executable itself.
lens_add_game(coindash
    SOURCES coin.cpp player.cpp game.cpp
    PROJECT lens.json)
