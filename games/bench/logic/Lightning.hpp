#pragma once

namespace Bench {

    // The flash of lightning at `time` seconds, from 0 (dark) to 1 (the brightest): in every window of five seconds there is one strike at a random moment, a sharp flash and a weaker one a
    // quarter of a second later, each dying away fast. The same time and seed always give the same flash, on every machine.
    [[nodiscard]] float lightningFlash(double time, unsigned seed);

} // Bench
