#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include "Docks.hpp"
#include "Geometry.hpp"
#include "Kit.hpp"
#include "Scatter.hpp"

namespace Bench {

    namespace {

        using Lens::Vec3;

        constexpr const char* cityPack = "pack_city_props";
        constexpr const char* streetPack = "pack_street_assets";
        constexpr const char* fencePack = "pack_urban_fence";

        // Something to put in the street: a whole model or a part of a pack, and how big it is in metres (by its height or by its longest side).
        struct Thing {
            const char* model; // a model's folder, or a pack's
            const char* part;  // "" for a whole model
            float size;
            FitBy by;
        };

        // Puts it down. Returns whether it was there to put.
        bool put(SceneContext& c, const Thing& thing, const Vec3& position, float yaw, float scale = 1.0f)
        {
            const Fit f = fitAt(position, thing.size * scale, thing.by, yaw);
            return !(thing.part[0] == '\0' ? placeFitted(c, thing.model, f) : placePart(c, thing.model, thing.part, f)).isNull();
        }

        const Thing& pickOne(const std::vector<Thing>& things, std::mt19937& random)
        {
            return things[random() % things.size()];
        }

        // Puts one of `things` at every spot (each with the spot's turn and scale), and says how many were put.
        size_t putAt(SceneContext& c, const std::vector<Thing>& things, const std::vector<Spot>& spots, float height, float yawOffset = 0.0f)
        {
            size_t put_ = 0;
            for (const Spot& s : spots) {
                if (put(c, pickOne(things, c.random()), {s.position.x, height, s.position.z}, s.yawDegrees + yawOffset, s.scale)) ++put_;
            }
            return put_;
        }

        // A building of the front row: how wide it is along the street, which way it faces (its yaw), and the gap after it (an alley when wide).
        struct Building {
            const char* model;
            float width;
            float yaw;
            float gap;
        };

        const Building frontRow[] = {{"ruin_polygraphenwerk", 36.0f, 0.0f, 2.0f}, {"storefront_garage", 14.0f, 0.0f, 0.0f}, {"apartment_complex", 28.0f, 0.0f, 0.0f}, {"storefront_shop", 12.0f, 0.0f, 7.0f},
                                     {"soviet_apartment", 30.0f, 0.0f, 0.0f}, {"speicher_leipzig", 28.0f, 0.0f, 2.0f}, {"postwar_residential", 40.0f, 0.0f, 7.0f}};

        // How a building model is made to fit a length along the street: the long side of the model runs along the street, whichever way it was made, and no building is taller than `maxHeight`.
        struct BuildingFit {
            float scale;
            float length;   // along the street, after scaling
            float thin;     // across it
            bool turned;    // the model was made with its long side along z
        };
        BuildingFit fitBuilding(const ModelBox& box, float width, float maxHeight)
        {
            const bool turned = box.depth() > box.width();
            const float longSide = turned ? box.depth() : box.width();
            const float scale = std::min(width / longSide, maxHeight / std::max(box.height(), 1.0e-3f));
            return {scale, longSide * scale, (turned ? box.width() : box.depth()) * scale, turned};
        }
        constexpr float tallestBuilding = 26.0f;

        // Places a building model fitted to `width` along the street, with its centre where `centre` says for that fit (it knows how deep the building came out), and turned further by `yaw`; counts it in the layout when it was
        // placed. Returns the fit (how much room the building takes), or nothing when the size of the model is missing.
        std::optional<BuildingFit> placeBuilding(SceneContext& context, DocksLayout& layout, const char* model, float width, float yaw, const std::function<Vec3(const BuildingFit&)>& centre)
        {
            const ModelBox* box = findModelBox(model);
            if (box == nullptr) {
                noteMissing(std::string("the size of the model ") + model + " (run tools/measure_bench_models.py)");
                return std::nullopt;
            }
            const BuildingFit fit = fitBuilding(*box, width, tallestBuilding);
            if (!placeFitted(context, model, fitAt(centre(fit), fit.length, fit.turned ? FitBy::Depth : FitBy::Width, (fit.turned ? 90.0f : 0.0f) + yaw)).isNull()) ++layout.buildings;
            return fit;
        }
        constexpr float backRowWidth = 53.0f;   // the buildings behind the street, side by side: each this wide
        constexpr float backRowZ = -76.0f;
        constexpr float sideBuildingWidth = 51.0f;
        constexpr float sideBuildingZ = -90.0f;

        // How a car lies: the cars whose long side runs along z are turned a quarter to lie along the street.
        float carYaw(const char* model)
        {
            const ModelBox* box = findModelBox(model);
            return box != nullptr && box->depth() > box->width() ? 90.0f : 0.0f;
        }

    } // namespace

    void planStreet(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& layout, const DocksParts& parts)
    {
        SceneContext* c = &context;
        const float quay = layout->quayHeight;
        const float walk = quay + 0.18f;                      // the top of the sidewalks
        const float lowX = -layout->halfWidth + 5.0f;
        const float highX = layout->halfWidth - 5.0f;

        // --- The ground: the apron, the sidewalks with their curbs, the road with its markings, the yard ---------------------------------------------------------------------------------------------
        if (parts.ground) {
            plan.add("Ground", [c, layout, quay, lowX, highX] {
                const Lens::MaterialHandle apron = pbrMaterial(*c, "concrete_floor_damaged_01", {0.8f, 0.82f, 0.85f, 1.0f}, 0.7f, {0.2f, 0.2f, 0.21f, 1.0f});
                const Lens::MaterialHandle road = pbrMaterial(*c, "asphalt_floor", {0.42f, 0.44f, 0.48f, 1.0f}, 0.4f, {0.07f, 0.07f, 0.08f, 1.0f}); // wet: the lamps are in it
                const Lens::MaterialHandle yard = pbrMaterial(*c, "cracked_concrete", {0.7f, 0.72f, 0.75f, 1.0f}, 0.8f, {0.17f, 0.17f, 0.18f, 1.0f});
                const Lens::MaterialHandle paving = pbrMaterial(*c, "overgrown_concrete_pavers", {0.75f, 0.77f, 0.8f, 1.0f}, 0.8f, {0.2f, 0.2f, 0.2f, 1.0f});
                const Lens::MaterialHandle stone = pbrMaterial(*c, "old_stone_wall", {0.55f, 0.57f, 0.62f, 1.0f}, 1.0f, {0.18f, 0.18f, 0.2f, 1.0f});
                const Lens::MaterialHandle paint = pbrMaterial(*c, "concrete_pavement_02", {1.0f, 0.95f, 0.7f, 1.0f}, 0.7f, {0.55f, 0.54f, 0.48f, 1.0f});
                const float width = layout->halfWidth * 2.0f;
                placeMesh(*c, "Apron", c->makeMesh(tiledPlane(width, 14.0f, 4.0f)), apron, {0.0f, quay, -7.0f});
                placeMesh(*c, "Sidewalk near", c->makeMesh(boxMesh(width, 0.18f, 4.0f, 3.0f)), paving, {0.0f, quay, -16.0f});
                placeMesh(*c, "Sidewalk far", c->makeMesh(boxMesh(width, 0.18f, 6.0f, 3.0f)), paving, {0.0f, quay, -35.0f});
                placeMesh(*c, "Road", c->makeMesh(tiledPlane(width, 14.0f, 4.0f)), road, {0.0f, quay + 0.005f, -25.0f});
                placeMesh(*c, "Curb near", c->makeMesh(boxMesh(width, 0.2f, 0.3f, 1.0f)), stone, {0.0f, quay, -18.15f});
                placeMesh(*c, "Curb far", c->makeMesh(boxMesh(width, 0.2f, 0.3f, 1.0f)), stone, {0.0f, quay, -31.85f});
                placeMesh(*c, "Yard", c->makeMesh(tiledPlane(width, layout->depth - 38.0f, 5.0f)), yard, {0.0f, quay, -38.0f - (layout->depth - 38.0f) * 0.5f});
                // The markings: a dashed line down the middle, and two crossings.
                const Lens::MeshHandle dash = c->makeMesh(boxMesh(3.0f, 0.012f, 0.18f, 1.0f));
                for (float x = lowX; x < highX; x += 6.0f) placeMesh(*c, "Marking", dash, paint, {x, quay + 0.006f, -25.0f});
                const Lens::MeshHandle stripe = c->makeMesh(boxMesh(0.5f, 0.012f, 12.0f, 1.0f));
                for (const float x : {-62.0f, 58.0f}) {
                    for (int i = 0; i < 9; ++i) placeMesh(*c, "Crossing", stripe, paint, {x + 1.0f * static_cast<float>(i), quay + 0.006f, -25.0f});
                }
            }, 6.0);
        }

        // --- The buildings: a continuous front along the sidewalk, each a real model, with alleys between some, and the factory fronts behind ----------------------------------------------------------
        if (parts.buildings) {
            plan.add("Buildings, front row", [c, layout, quay, lowX] {
                float cursor = lowX;
                for (const Building& b : frontRow) {
                    const std::optional<BuildingFit> fit = placeBuilding(*c, *layout, b.model, b.width, b.yaw, [&](const BuildingFit& f) { return Vec3{cursor + f.length * 0.5f, quay, layout->buildingFront - f.thin * 0.5f}; });
                    const float length = fit ? fit->length : b.width;
                    if (fit && b.gap >= 6.0f) layout->alleys.push_back({cursor + length + b.gap * 0.5f, layout->buildingFront - 14.0f, b.gap});
                    cursor += length + b.gap;
                }
            }, 40.0);
        }
        if (parts.backBuildings) {
            plan.add("Buildings, behind", [c, layout, quay] {
                // Whole buildings, each a scanned or modelled model fitted to its place: the modular facades of the asset list are kits of pieces laid out for choosing, not buildings, and drawn as one they are
                // a scatter of floating windows and walls.
                const char* const backRow[] = {"speicher_leipzig", "soviet_apartment", "ruin_polygraphenwerk", "postwar_residential", "apartment_complex"};
                for (int i = 0; i < 5; ++i) {
                    static_cast<void>(placeBuilding(*c, *layout, backRow[i], backRowWidth, 0.0f, [&](const BuildingFit&) { return Vec3{-106.0f + backRowWidth * static_cast<float>(i), quay, backRowZ}; }));
                }
                for (const auto& [model, x] : {std::pair{"postwar_residential", -132.0f}, std::pair{"soviet_apartment", 132.0f}}) {
                    static_cast<void>(placeBuilding(*c, *layout, model, sideBuildingWidth, x < 0.0f ? 90.0f : -90.0f, [&](const BuildingFit&) { return Vec3{x, quay, sideBuildingZ}; }));
                }
                for (const auto& [model, x, z, size] : {std::tuple{"destroyed_manufactory", 70.0f, -92.0f, 14.0f}, std::tuple{"abandoned_factory_b", 104.0f, -100.0f, 30.0f}}) {
                    if (!placeFitted(*c, model, fitAt({x, quay, z}, size, FitBy::LongestSide, 0.0f)).isNull()) ++layout->buildings;
                }
            }, 10.0);
        }

        // --- Vehicles: cars at both kerbs, a crashed bus, tyres and wrecks -------------------------------------------------------------------------------------------------------------------------------
        if (parts.vehicles) {
            plan.add("Abandoned cars", [c, layout, quay, lowX, highX] {
                static const char* const cars[] = {"car_cadillac_dirty", "car_crashed", "car_bmw_e30", "car_hudson_hornet", "car_sedan", "covered_car"};
                std::mt19937& random = c->random();
                for (const auto& [z, flip] : {std::pair{-20.8f, 0.0f}, std::pair{-29.2f, 180.0f}}) {
                    LineSpec spec;
                    spec.spacing = 7.5f;
                    spec.spacingJitter = 0.35f;
                    spec.sideJitter = 0.5f;
                    spec.yawJitter = 5.0f;
                    for (const Spot& s : alongLine({lowX, quay, z}, {highX, quay, z}, spec, random)) {
                        if (random() % 100 < 42) continue; // not every place has one
                        const char* car = cars[random() % 6];
                        if (!placeFitted(*c, car, fitAt({s.position.x, quay + 0.01f, z}, 4.6f, FitBy::LongestSide, carYaw(car) + flip + (random() % 6 == 0 ? 180.0f : 0.0f) + (s.yawDegrees))).isNull()) ++layout->vehicles;
                    }
                }
                if (!placeFitted(*c, "abandoned_bus", fitAt({-70.0f, quay + 0.01f, -25.0f}, 11.0f, FitBy::LongestSide, 0.0f + carYaw("abandoned_bus"))).isNull()) ++layout->vehicles;
            }, 24.0);
        }

        // --- Street furniture: along the sidewalks, the road and in the alleys ---------------------------------------------------------------------------------------------------------------------
        if (parts.props) {
            plan.add("Sidewalk furniture", [c, layout, walk, lowX, highX] {
                std::mt19937& random = c->random();
                const std::vector<Thing> benches = {{"park_bench_a", "", 1.9f, FitBy::LongestSide}, {"park_bench_b", "", 1.9f, FitBy::LongestSide}, {cityPack, "ParkBenchLong_ParkBenchLong_shader_0", 2.0f, FitBy::LongestSide},
                                                    {cityPack, "ConcreteBench_ConcreteBench_shader_0", 1.9f, FitBy::LongestSide}, {cityPack, "Bench_BenchA_shader_0", 1.8f, FitBy::LongestSide}};
                const std::vector<Thing> bins = {{cityPack, "TrashCanLarge_TrashCanLarge_shader_0", 1.1f, FitBy::Height}, {cityPack, "TrashCanSmall_TrashCanSmall_shader_0", 0.9f, FitBy::Height},
                                                 {cityPack, "TrashCommercial_TrashCommercial_shader_0", 1.1f, FitBy::Height}, {cityPack, "TrashCanCap_TrashCanCap_shader_0", 1.2f, FitBy::Height}};
                size_t made = 0;
                LineSpec spec;
                spec.spacingJitter = 0.3f;
                for (const float z : {-14.7f, -36.6f}) { // the sidewalk by the sea, and the one by the buildings
                    spec.spacing = 26.0f;
                    spec.yawJitter = 6.0f;
                    spec.yawDegrees = z > -20.0f ? 90.0f : -90.0f;
                    made += putAt(*c, benches, alongLine({lowX, walk, z}, {highX, walk, z}, spec, random), walk);
                    spec.spacing = 14.0f;
                    spec.yawDegrees = 0.0f;
                    spec.yawJitter = 180.0f;
                    spec.sideJitter = 0.6f;
                    made += putAt(*c, bins, alongLine({lowX, walk, z}, {highX, walk, z}, spec, random), walk);
                    spec.sideJitter = 0.0f;
                }
                // Along the kerb: parking meters; hydrants; lamps' bases are with the lamps.
                spec = LineSpec{};
                spec.spacing = 8.5f;
                spec.spacingJitter = 0.15f;
                made += putAt(*c, {{cityPack, "ParkingMeter_ParkingMeter_shader_0", 1.3f, FitBy::Height}}, alongLine({lowX, walk, -17.55f}, {highX, walk, -17.55f}, spec, random), walk);
                spec.spacing = 46.0f;
                made += putAt(*c, {{cityPack, "FireHydrant_FireHydrant_shader_0", 0.9f, FitBy::Height}}, alongLine({lowX, walk, -17.3f}, {highX, walk, -17.3f}, spec, random), walk);
                spec.spacing = 52.0f;
                made += putAt(*c, {{cityPack, "PostBox_PostBox_shader_0", 1.1f, FitBy::Height}}, alongLine({lowX, walk, -36.9f}, {highX, walk, -36.9f}, spec, random), walk);
                spec.spacing = 41.0f;
                made += putAt(*c, {{"phone_booth", "", 2.4f, FitBy::Height}}, alongLine({lowX, walk, -15.0f}, {highX, walk, -15.0f}, spec, random), walk);
                spec.spacing = 38.0f;
                made += putAt(*c, {{"vending_machine", "", 1.9f, FitBy::Height}}, alongLine({lowX, walk, -37.0f}, {highX, walk, -37.0f}, spec, random), walk);
                spec.spacing = 36.0f;
                made += putAt(*c, {{"bicycle_old", "", 1.7f, FitBy::LongestSide}, {"bicycle_vintage", "", 1.7f, FitBy::LongestSide}}, alongLine({lowX, walk, -36.2f}, {highX, walk, -36.2f}, spec, random), walk);
                for (const float x : {-96.0f, 86.0f}) made += put(*c, {cityPack, "BusStop_Structure_shader_0", 5.5f, FitBy::LongestSide}, {x, walk, -15.4f}, 180.0f) ? 1 : 0;
                layout->props += made;
            }, 20.0);
            plan.add("Road: manholes, drains and the works", [c, layout, quay, lowX, highX] {
                std::mt19937& random = c->random();
                size_t made = 0;
                LineSpec spec;
                spec.spacing = 30.0f;
                spec.spacingJitter = 0.3f;
                spec.sideJitter = 2.5f;
                made += putAt(*c, {{cityPack, "Manhole_Manhole_shader_0", 0.8f, FitBy::LongestSide}}, alongLine({lowX, quay, -25.0f}, {highX, quay, -25.0f}, spec, random), quay + 0.015f);
                spec = LineSpec{};
                spec.spacing = 18.0f;
                spec.spacingJitter = 0.3f;
                made += putAt(*c, {{cityPack, "StormDrain_StornDrain_shader_0", 1.0f, FitBy::LongestSide}, {cityPack, "Grate_Grate_shader_0", 1.2f, FitBy::LongestSide}}, alongLine({lowX, quay, -18.7f}, {highX, quay, -18.7f}, spec, random), quay + 0.015f);
                // Three places where the road is being mended, or was: barriers, cones, a barrel and rubble.
                const std::vector<Thing> barriers = {{streetPack, "metal_barrier1_Metal_Barrier1_0", 2.6f, FitBy::LongestSide}, {streetPack, "metal_barrier_damaged1_Metal_Barrier1_Damaged_0", 2.6f, FitBy::LongestSide},
                                                     {streetPack, "red_barrier_Barrier_0", 2.0f, FitBy::LongestSide}, {streetPack, "concrete_barrier_Concrete_Barrier_0", 2.4f, FitBy::LongestSide}};
                const std::vector<Thing> cones = {{streetPack, "Cone_Cone_0", 0.45f, FitBy::Height}};
                const std::vector<Thing> debris = {{"construction_rubble", "", 2.2f, FitBy::LongestSide}, {"concrete_rubble_chunks", "", 1.2f, FitBy::LongestSide}, {"rubble_pile_scan", "", 1.8f, FitBy::LongestSide}, {"cracked_concrete_scan", "", 1.4f, FitBy::LongestSide}};
                for (const float x : {-92.0f, 2.0f, 74.0f}) {
                    made += putAt(*c, barriers, cluster({x, quay, -24.5f}, 4.0f, 5, 0.1f, random), quay);
                    made += putAt(*c, cones, cluster({x, quay, -24.5f}, 5.0f, 9, 0.05f, random), quay);
                    made += putAt(*c, debris, cluster({x, quay, -25.0f}, 3.0f, 4, 0.2f, random), quay);
                }
                layout->props += made;
            }, 14.0);
            plan.add("Litter and piles", [c, layout, walk, quay, lowX, highX] {
                std::mt19937& random = c->random();
                const std::vector<Thing> litter = {{"cardboard_boxes", "", 0.5f, FitBy::Height}, {streetPack, "Cardboard_Box_Cardboard_0", 0.6f, FitBy::Height}, {streetPack, "trashbag_trash1_0", 0.75f, FitBy::LongestSide},
                                                   {streetPack, "trashbag2_trash2_0", 0.75f, FitBy::LongestSide}, {streetPack, "Barrel_Barrel_0", 0.9f, FitBy::Height}, {cityPack, "pallet1_Pallet_shader_0", 1.2f, FitBy::LongestSide},
                                                   {streetPack, "Bottle_bottle1_0", 0.25f, FitBy::Height}, {streetPack, "cup1_cup1_0", 0.12f, FitBy::Height}};
                size_t made = 0;
                made += putAt(*c, litter, scatterRect(lowX, -14.2f, highX, -17.7f, walk, 70, 0.9f, 0.25f, random), walk);   // the sidewalk by the sea
                made += putAt(*c, litter, scatterRect(lowX, -32.3f, highX, -37.8f, walk, 130, 0.8f, 0.25f, random), walk); // the sidewalk by the buildings
                made += putAt(*c, litter, scatterRect(lowX, -3.0f, highX, -13.0f, quay, 90, 1.5f, 0.25f, random), quay);   // the apron
                made += putAt(*c, litter, scatterRect(lowX, -19.0f, highX, -31.0f, quay, 70, 2.0f, 0.2f, random), quay);   // the road
                made += putAt(*c, litter, scatterRect(lowX, -42.0f, highX, -150.0f, quay, 160, 2.2f, 0.3f, random), quay); // the yard
                // Heaps: where rubbish has been put against the walls and gathers.
                // Light things for the many heaps (the photoscans of rubble are 100 000 triangles each: a few of them are put apart).
                const std::vector<Thing> heaps = {{"cardboard_boxes", "", 0.6f, FitBy::Height}, {streetPack, "trashbag_trash1_0", 0.8f, FitBy::LongestSide}, {streetPack, "trashbag2_trash2_0", 0.8f, FitBy::LongestSide},
                                                  {streetPack, "Cardboard_Box_Cardboard_0", 0.6f, FitBy::Height}, {streetPack, "Barrel_Barrel_0", 0.9f, FitBy::Height}};
                for (int i = 0; i < 26; ++i) {
                    const Vec3 at{randomBetween(random, lowX, highX), walk, randomBetween(random, -37.4f, -36.0f)};
                    made += putAt(*c, heaps, cluster(at, 2.2f, 6, 0.25f, random), walk);
                }
                const std::vector<Thing> scans = {{"rubble_pile_scan", "", 2.2f, FitBy::LongestSide}, {"construction_rubble", "", 2.6f, FitBy::LongestSide}};
                for (int i = 0; i < 5; ++i) made += putAt(*c, scans, cluster({randomBetween(random, lowX, highX), walk, randomBetween(random, -37.4f, -36.0f)}, 1.0f, 1, 0.0f, random), walk);
                layout->props += made;
            }, 22.0);
            plan.add("Alleys", [c, layout, quay] {
                std::mt19937& random = c->random();
                size_t made = 0;
                const std::vector<Thing> alleyStuff = {{cityPack, "Dumpster_Dumpster_shader_0", 2.0f, FitBy::LongestSide}, {"dumpster", "", 2.0f, FitBy::LongestSide}, {cityPack, "Tarp_Tarp_shader_0", 2.0f, FitBy::LongestSide},
                                                       {cityPack, "TarpCrate1_Crate1_shader_0", 0.9f, FitBy::Height}, {cityPack, "TarpCrate2_Crate2_shader_0", 0.8f, FitBy::Height}, {streetPack, "Bin_Bin_0", 1.1f, FitBy::Height},
                                                       {"cardboard_boxes", "", 0.6f, FitBy::Height}, {"tyre_pile", "", 1.3f, FitBy::LongestSide}};
                for (const DocksLayout::Alley& a : layout->alleys) {
                    made += putAt(*c, alleyStuff, scatterRect(a.x - a.width * 0.5f + 0.8f, -39.0f, a.x + a.width * 0.5f - 0.8f, -60.0f, quay, 22, 1.4f, 0.2f, random), quay);
                    placePart(*c, fencePack, "PanelStyle_A_T_graffiti8_0", fitAt({a.x, quay, -60.5f}, a.width, FitBy::LongestSide, 0.0f));  // a graffitied wall at the end
                    place(*c, "modular_fire_escape", {{a.x - a.width * 0.5f - 0.05f, quay, -45.0f}, 1.4f, 90.0f});
                    ++made;
                }
                layout->props += made;
            }, 8.0);
            plan.add("Scaffolding", [c, layout, quay] {
                // A building under repair, or that was: scaffolding along its front, with its stairs.
                size_t made = 0;
                for (int i = 0; i < 4; ++i) made += placeFitted(*c, "scaffolding_wood", fitAt({-20.0f + 7.2f * static_cast<float>(i), quay, layout->buildingFront + 1.6f}, 7.0f, FitBy::LongestSide, 90.0f)).isNull() ? 0 : 1;
                made += placeFitted(*c, "scaffold_stairs_steel", fitAt({8.0f, quay, layout->buildingFront + 2.0f}, 4.0f, FitBy::LongestSide, 0.0f)).isNull() ? 0 : 1;
                layout->props += made;
            }, 6.0);
        }

        // --- What grows in the cracks ----------------------------------------------------------------------------------------------------------------------------------------------------------------------
        if (parts.vegetation) {
            plan.add("Weeds and moss", [c, layout, walk, quay, lowX, highX] {
                std::mt19937& random = c->random();
                const std::vector<Thing> low = {{"nettle_plant", "", 0.7f, FitBy::Height}, {"weed_plant_02", "", 0.6f, FitBy::Height}, {"dandelion_01", "", 0.35f, FitBy::Height}, {"fern_02", "", 0.5f, FitBy::Height},
                                                {"periwinkle_plant", "", 0.35f, FitBy::Height}, {"shrub_03", "", 0.9f, FitBy::Height}, {"shrub_02", "", 0.8f, FitBy::Height}};
                size_t made = 0;
                made += putAt(*c, low, scatterRect(lowX, -14.1f, highX, -17.9f, walk, 160, 0.7f, 0.3f, random), walk);    // in the joints of the sidewalk by the sea
                made += putAt(*c, low, scatterRect(lowX, -32.1f, highX, -37.9f, walk, 220, 0.7f, 0.3f, random), walk);    // and the one by the buildings
                made += putAt(*c, low, scatterRect(lowX, -38.0f, highX, -42.0f, quay, 200, 0.8f, 0.3f, random), quay);    // at the feet of the walls
                made += putAt(*c, low, scatterRect(lowX, -1.0f, highX, -13.5f, quay, 90, 1.2f, 0.3f, random), quay);      // the apron
                made += putAt(*c, low, scatterRect(lowX, -45.0f, highX, -140.0f, quay, 260, 1.5f, 0.4f, random), quay);   // the yard
                made += putAt(*c, {{"moss_01", "", 0.9f, FitBy::LongestSide}}, scatterRect(lowX, -32.1f, highX, -37.9f, walk, 8, 8.0f, 0.3f, random), walk);
                layout->plants += made;
            }, 10.0);
            plan.add("Dead trees", [c, layout, walk, quay] {
                std::mt19937& random = c->random();
                size_t made = 0;
                for (int i = 0; i < 6; ++i) { // in planters on the sidewalk by the buildings
                    const Vec3 at{-110.0f + 42.0f * static_cast<float>(i) + randomBetween(random, -4.0f, 4.0f), walk, -34.2f};
                    placeFitted(*c, "planter_box_01", fitAt(at, 1.4f, FitBy::LongestSide, 0.0f));
                    made += put(*c, {"old_tree", "", 5.0f, FitBy::Height}, at, randomBetween(random, 0.0f, 360.0f)) ? 1 : 0;
                }
                for (int i = 0; i < 12; ++i) {
                    const Vec3 at{randomBetween(random, -120.0f, 120.0f), quay, randomBetween(random, -50.0f, -140.0f)};
                    made += put(*c, i % 2 == 0 ? Thing{"dead_tree_trunk", "", 6.0f, FitBy::Height} : Thing{"tree_stump_01", "", 0.8f, FitBy::Height}, at, randomBetween(random, 0.0f, 360.0f)) ? 1 : 0;
                }
                layout->plants += made;
            }, 8.0);
        }

        // --- Light: street lamps along both sidewalks, and the glow of lit rooms -----------------------------------------------------------------------------------------------------------------------
        if (parts.lights) {
            plan.add("Street lamps and windows", [c, layout, walk, quay, lowX, highX] {
                std::mt19937& random = c->random();
                Lens::Scene& scene = c->engine().scene();
                LineSpec spec;
                spec.spacing = 20.0f;
                spec.spacingJitter = 0.08f;
                size_t index = 0;
                for (const float z : {-17.4f, -32.6f}) {
                    for (const Spot& s : alongLine({lowX, walk, z}, {highX, walk, z}, spec, random)) {
                        place(*c, "street_lamp_01", {{s.position.x, walk, z}, 1.1f, z > -20.0f ? 0.0f : 180.0f});
                        if (++index % 5 == 0) continue; // a dead lamp
                        const Vec3 head{s.position.x, walk + 4.2f, z + (z > -20.0f ? 0.4f : -0.4f)};
                        layout->lamps.push_back(head);
                        const Lens::EntityId light = scene.create("Lamp").setPointLight({.color = {1.0f, 0.72f, 0.4f}, .intensity = 45.0f, .radius = 40.0f});
                        scene.transform(light).position = head;
                        c->keep(light);
                    }
                }
                // Rooms with a light on: a warm or a cold glow behind a few windows of the front row.
                for (int i = 0; i < 70; ++i) { // with the lamps, the fires and the searchlights, under the engine's 128 lights
                    const bool warm = random() % 10 < 6;
                    const Lens::Color colour = warm ? Lens::Color{1.0f, 0.68f, 0.38f} : Lens::Color{0.6f, 0.8f, 1.0f};
                    const Lens::EntityId light = scene.create("Window").setPointLight({.color = colour, .intensity = randomBetween(random, 10.0f, 20.0f), .radius = 12.0f});
                    scene.transform(light).position = {randomBetween(random, lowX, highX), quay + randomBetween(random, 3.5f, 15.0f), layout->buildingFront - 1.5f};
                    c->keep(light);
                }
            }, 8.0);
        }
    }

} // Bench
