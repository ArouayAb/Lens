# A program that uses an installed Lens the way a user's game does: find_package, link Lens::lens, include <lens/lens.hpp>.
cmake_minimum_required(VERSION 3.25)
project(LensConsumer LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Lens 0.2 REQUIRED CONFIG)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE Lens::lens)
