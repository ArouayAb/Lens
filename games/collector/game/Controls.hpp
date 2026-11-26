#pragma once

#include <lens/lens.hpp>

namespace Collector {

    // What the player can do in Collector, as actions (see Lens::Actions): the keys and gamepad inputs that do them are the player's to change, and the engine
    // saves the choice in the settings file. The game only asks "how far is move_x", never "is D down". (The keys 0 to 9 and F-keys of the developer tools
    // are not actions: they are not for players.)
    struct Controls {
        Lens::ActionHandle moveX;   // -1 left, +1 right: A D, the arrows, the left stick, the d-pad
        Lens::ActionHandle moveY;   // -1 away from the camera, +1 towards it: W S, the arrows, the left stick, the d-pad
        Lens::ActionHandle restart; // R, Y
        Lens::ActionHandle quit;    // Escape, Back
    };

    // Defines the actions, with their default bindings, and returns them. Defining them again gives the same handles.
    [[nodiscard]] Controls defineControls(Lens::Actions& actions);

} // Collector
