#pragma once

#include "zoom/server/analyze/AnalyzeMethods.hpp"
#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/world/WorldHost.hpp"

namespace Zoom {

    // Registers the methods that look at the world and change it: world.list, world.get, world.query, world.bounds, assets.list and assets.stats (observers); world.set, world.spawn, world.destroy, scene.load and scene.save
    // (the controller); camera.get and camera.ray (observers), camera.set, camera.follow and camera.clear (the controller). An entity is told as the entry of a scene file, the same description the loader reads.
    // A change that was made is told to the clients as an `edit` event (`events`). Every change is made when the request runs, at the start of a frame.
    void registerWorldMethods(MethodTable& table, WorldHost& world, EventSink events);

} // Zoom
