#pragma once

#include <memory>
#include "BenchScene.hpp"

namespace Bench {

    struct WeatherState;

    // A storm over the docks: rain from many emitters (hundreds of thousands of particles alive at once), mist drifting low along the street, and lightning that lights the whole scene for a moment.
    // The rain is made of the engine's particles and nothing else (the engine's particles are billboards in a cone: the area the rain covers is a row of cones, finding 23).
    class Weather {
    public:
        struct Density {
            int rainEmitters;       // along the street
            int particlesEach;      // alive at once from each
            int mistEmitters;
        };
        [[nodiscard]] static Density densityFor(Preset preset);

        // The density times a load: the particles of each emitter, up to what an emitter can hold, then more emitters.
        [[nodiscard]] static Density scaled(const Density& density, float scale);

        static std::shared_ptr<Weather> plan(SceneContext& context, BuildPlan& plan, const Density& density);
        // The lightning, by the time into the scene.
        void update(SceneContext& context, double time);
        [[nodiscard]] size_t rainEmitters() const;

    private:
        std::shared_ptr<WeatherState> state_;
    };

} // Bench
