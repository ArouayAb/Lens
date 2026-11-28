#pragma once

#include <memory>
#include <vector>
#include "BenchScene.hpp"
#include "Waves.hpp"

namespace Bench {

    // The sea of the docks, moving. The engine has no water and cannot change a mesh once it is made (docs/benchmark.md, findings 3 and 10), so the waves are a loop of meshes: one patch of the sea
    // (see Waves.hpp: it repeats over its size and over its period) made at every moment of the loop, and the tiles that cover the sea take the mesh of the moment, every frame. The things that
    // float (the ships) sit on the same waves, which are worked out from the same formula. The more the preset can take, the more moments and the finer the patch.
    class Water {
    public:
        // How many moments of the loop, and how many cells to a patch, for a preset.
        struct Detail {
            int keyframes;
            int cells;
        };
        [[nodiscard]] static Detail detailFor(Preset preset);

        // Adds the making of the sea to `plan`: the meshes (in batches, with labels) and the tiles. `centre` is the middle of the front edge of the area, `tilesX` by `tilesZ` patches of it.
        static std::shared_ptr<Water> plan(SceneContext& context, BuildPlan& plan, float seaLevel, int tilesX = 7, int tilesZ = 7);

        // Puts the sea at `time` (seconds of the scene) and moves what floats.
        void update(double time);

        // Something that floats: it rises and falls with the waves at its place and leans with them (`lean`: 0 not at all, 1 as the surface does). `restPosition` is where it is at the sea's level.
        void addFloater(Lens::EntityId root, const Lens::Vec3& restPosition, float yawDegrees, float lean = 0.4f);

        [[nodiscard]] const WaveField& field() const { return field_; }
        [[nodiscard]] size_t keyframeCount() const { return meshes_.size(); }
        [[nodiscard]] size_t tileCount() const { return tiles_.size(); }
        [[nodiscard]] size_t floaterCount() const { return floaters_.size(); }
        // Which moment of the loop a time is, for tests.
        [[nodiscard]] size_t keyframeAt(double time) const;

        Water(SceneContext& context, float seaLevel, Detail detail);

    private:
        struct Floater {
            Lens::EntityId root;
            Lens::Vec3 rest;
            float yawDegrees;
            float lean;
        };

        SceneContext* context_;
        float seaLevel_;
        Detail detail_;
        WaveField field_;
        std::vector<Lens::MeshHandle> meshes_;
        Lens::MaterialHandle material_;
        std::vector<Lens::EntityId> tiles_;
        std::vector<Floater> floaters_;
        size_t shown_{static_cast<size_t>(-1)};
    };

} // Bench
