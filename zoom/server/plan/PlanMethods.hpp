#pragma once

#include "zoom/server/methods/MethodTable.hpp"
#include "zoom/server/plan/PlanRunner.hpp"

namespace Zoom {

    // Registers plan.run: the steps of a plan in one request (see Plan.hpp), answered when the last one is done, with every step's result in order. The engine must be paused. For the controller.
    void registerPlanMethods(MethodTable& table, PlanRunner& runner);

} // Zoom
