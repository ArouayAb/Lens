#pragma once

#include <lens/lens.hpp>
#include "Options.hpp"

namespace Bench {

    // The settings of the engine for a preset and a choice of window and resolution. Ultra is every feature of the engine at its best: it is what the score is calibrated on. The lower presets turn
    // things down in the order that costs the most: they are for machines that cannot run ultra, and their scores are only compared with each other.
    void applyPreset(Lens::EngineSettings& settings, const Options& options);

} // Bench
