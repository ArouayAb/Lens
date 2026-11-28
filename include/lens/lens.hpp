#pragma once

// Lens: include this one header to use everything.
//
//     #include <lens/lens.hpp>
//     int main() { auto engine = Lens::Engine::create({.window = {.title = "My game"}}); engine->run(); }

#include <lens/input/Actions.hpp>
#include <lens/Api.hpp>
#include <lens/app/Application.hpp>
#include <lens/assets/Assets.hpp>
#include <lens/audio/Audio.hpp>
#include <lens/scene/Components.hpp>
#include <lens/canvas/Canvas.hpp>
#include <lens/scene/DebugDraw.hpp>
#include <lens/app/Engine.hpp>
#include <lens/app/Game.hpp>
#include <lens/Error.hpp>
#include <lens/scene/Physics.hpp>
#include <lens/profiling/Profiler.hpp>
#include <lens/Handles.hpp>
#include <lens/input/Input.hpp>
#include <lens/Ptr.hpp>
#include <lens/scene/Scene.hpp>
#include <lens/scene/Entity.hpp>
#include <lens/app/Settings.hpp>
#include <lens/profiling/Stats.hpp>
#include <lens/app/Window.hpp>
#include <lens/core/Math.hpp>
#include <lens/core/Geometry.hpp>
#include <lens/core/Shapes.hpp>
