// lens_meshlod: makes the levels of detail of the meshes of glTF models, with zeux's meshoptimizer, and writes them beside each model (`castle.gltf` gets `castle.lods`). The engine reads that file with the
// model and draws a coarser level of a mesh when it is far enough that the difference is under `graphics.lodPixelError` pixels (docs/assets.md). The levels use the same vertices as the mesh, so a level
// costs only its indices.
//
//   lens_meshlod [options] FILE_OR_FOLDER...      (.gltf and .glb files, folders are searched)
//     --ratios 0.5,0.25,0.1,0.04   the share of the triangles each level keeps, of the full mesh (default as shown)
//     --min-triangles N            meshes with fewer triangles than this get no levels (default 500)
//     --force                      make the file even when it is newer than the model
//     --jobs N                     models done at the same time (default: the cores)
#include <meshoptimizer.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "engine/assets/GltfImporter.hpp"
#include "engine/geometry/MeshLodFile.hpp"

namespace fs = std::filesystem;
using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Settings {
        std::vector<float> ratios{0.5f, 0.25f, 0.10f, 0.04f};
        size_t minTriangles{500};
        bool force{false};
        unsigned jobs{0};
    };

    // The levels of one mesh: each simplified from the full mesh (not from the level before: errors do not pile up) to its share of the triangles, kept only if it is a real step down from the last level.
    std::vector<MeshLod> levelsOf(const MeshData& mesh, const Settings& settings)
    {
        std::vector<MeshLod> lods;
        if (mesh.indices.size() / 3 < settings.minTriangles) return lods;

        std::vector<float> positions(mesh.vertices.size() * 3);
        std::vector<float> attributes(mesh.vertices.size() * 5); // the normal and the uv: simplifying keeps what the lighting and the texture need
        float low[3] = {1e30f, 1e30f, 1e30f}, high[3] = {-1e30f, -1e30f, -1e30f};
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            const Vertex& v = mesh.vertices[i];
            const float p[3] = {v.position.x, v.position.y, v.position.z};
            for (int c = 0; c < 3; ++c) {
                positions[i * 3 + static_cast<size_t>(c)] = p[c];
                low[c] = std::min(low[c], p[c]);
                high[c] = std::max(high[c], p[c]);
            }
            const float a[5] = {v.normal.x, v.normal.y, v.normal.z, v.uv.x, v.uv.y};
            for (int c = 0; c < 5; ++c) attributes[i * 5 + static_cast<size_t>(c)] = a[c];
        }
        const float radius = 0.5f * std::sqrt((high[0] - low[0]) * (high[0] - low[0]) + (high[1] - low[1]) * (high[1] - low[1]) + (high[2] - low[2]) * (high[2] - low[2]));
        if (!(radius > 0.0f)) return lods;
        const float scale = meshopt_simplifyScale(positions.data(), mesh.vertices.size(), sizeof(float) * 3); // what the simplifier's relative error is a share of
        const float weights[5] = {1.0f, 1.0f, 1.0f, 0.5f, 0.5f};

        size_t previous = mesh.indices.size();
        float previousError = 0.0f;
        for (const float ratio : settings.ratios) {
            const size_t target = std::max<size_t>(static_cast<size_t>(static_cast<float>(mesh.indices.size()) * ratio) / 3 * 3, 36);
            if (target >= previous * 9 / 10) continue; // not worth a level
            std::vector<uint32_t> out(mesh.indices.size());
            float relative = 0.0f;
            const size_t count = meshopt_simplifyWithAttributes(out.data(), mesh.indices.data(), mesh.indices.size(), positions.data(), mesh.vertices.size(), sizeof(float) * 3, attributes.data(),
                                                               sizeof(float) * 5, weights, 5, nullptr, target, 0.1f, 0, &relative);
            out.resize(count);
            if (count == 0 || count >= previous * 9 / 10) continue; // the simplifier could not get there (a mesh of parts that must stay)
            const float error = std::max(relative * scale / radius, std::nextafter(previousError, 1.0f) * 1.0001f + 1e-5f); // a share of the radius, and always bigger than the level before
            lods.push_back({std::move(out), error});
            previous = count;
            previousError = error;
        }
        return lods;
    }

    struct Totals {
        std::atomic<uint64_t> models{0}, skipped{0}, failed{0}, meshes{0}, levelled{0}, trianglesBefore{0}, trianglesCoarsest{0};
        std::mutex output;
    };

    void process(const fs::path& model, const Settings& settings, Totals& totals)
    {
        const fs::path target = meshLodPath(model);
        std::error_code ignored;
        if (!settings.force && fs::exists(target, ignored) && fs::last_write_time(target, ignored) >= fs::last_write_time(model, ignored)) {
            ++totals.skipped;
            return;
        }
        try {
            const PreparedModel prepared = prepareGltf(model, false);
            std::vector<MeshLodSet> sets;
            for (const MeshData& mesh : prepared.meshes) {
                MeshLodSet set;
                set.vertexCount = static_cast<uint32_t>(mesh.vertices.size());
                set.indexCount = static_cast<uint32_t>(mesh.indices.size());
                set.lods = levelsOf(mesh, settings);
                ++totals.meshes;
                totals.trianglesBefore += mesh.indices.size() / 3;
                if (!set.lods.empty()) {
                    ++totals.levelled;
                    totals.trianglesCoarsest += set.lods.back().indices.size() / 3;
                } else {
                    totals.trianglesCoarsest += mesh.indices.size() / 3;
                }
                sets.push_back(std::move(set));
            }
            const std::vector<uint8_t> bytes = writeMeshLods(sets);
            const fs::path partial = fs::path(target).concat(".partial"); // written whole, then renamed: the engine never finds half a file
            {
                std::ofstream out(partial, std::ios::binary);
                out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                if (!out) throw std::runtime_error("cannot write " + partial.string());
            }
            fs::rename(partial, target);
            ++totals.models;
        } catch (const std::exception& problem) {
            ++totals.failed;
            std::lock_guard lock(totals.output);
            std::cerr << "lens_meshlod: " << model.string() << ": " << problem.what() << "\n";
        }
    }

    bool isModel(const fs::path& path)
    {
        std::string extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return extension == ".gltf" || extension == ".glb";
    }

} // namespace

int main(int argc, char** argv)
{
    Settings settings;
    std::vector<fs::path> roots;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "lens_meshlod: " << argument << " needs a value\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (argument == "--ratios") {
            settings.ratios.clear();
            std::stringstream list(value());
            std::string item;
            while (std::getline(list, item, ',')) {
                const float ratio = static_cast<float>(std::atof(item.c_str()));
                if (!(ratio > 0.0f && ratio < 1.0f) || (!settings.ratios.empty() && ratio >= settings.ratios.back())) {
                    std::cerr << "lens_meshlod: --ratios are numbers between 0 and 1, getting smaller (0.5,0.25,0.1)\n";
                    return 2;
                }
                settings.ratios.push_back(ratio);
            }
            if (settings.ratios.empty()) { std::cerr << "lens_meshlod: --ratios needs numbers\n"; return 2; }
        } else if (argument == "--min-triangles") {
            settings.minTriangles = static_cast<size_t>(std::max(1, std::atoi(value().c_str())));
        } else if (argument == "--force") {
            settings.force = true;
        } else if (argument == "--jobs") {
            settings.jobs = static_cast<unsigned>(std::max(1, std::atoi(value().c_str())));
        } else if (argument == "--help" || argument == "-h") {
            std::cout << "lens_meshlod [--ratios 0.5,0.25,0.1,0.04] [--min-triangles N] [--force] [--jobs N] FILE_OR_FOLDER...\n";
            return 0;
        } else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "lens_meshlod: unknown option " << argument << " (see --help)\n";
            return 2;
        } else {
            roots.emplace_back(argument);
        }
    }
    if (roots.empty()) {
        std::cerr << "lens_meshlod: nothing to do (give models or folders; see --help)\n";
        return 2;
    }

    std::vector<fs::path> models;
    for (const fs::path& root : roots) {
        std::error_code error;
        if (fs::is_directory(root, error)) {
            for (const auto& entry : fs::recursive_directory_iterator(root, error)) {
                if (entry.is_regular_file() && isModel(entry.path())) models.push_back(entry.path());
            }
        } else if (fs::is_regular_file(root, error) && isModel(root)) {
            models.push_back(root);
        } else {
            std::cerr << "lens_meshlod: " << root.string() << " is not a glTF model or a folder\n";
            return 2;
        }
    }
    std::sort(models.begin(), models.end());

    Totals totals;
    std::atomic<size_t> next{0};
    const unsigned jobs = std::max(1u, settings.jobs != 0 ? settings.jobs : std::thread::hardware_concurrency());
    std::vector<std::thread> workers;
    for (unsigned j = 0; j < jobs; ++j) {
        workers.emplace_back([&] {
            for (size_t i = next++; i < models.size(); i = next++) process(models[i], settings, totals);
        });
    }
    for (std::thread& worker : workers) worker.join();

    std::printf("%llu models done, %llu up to date, %llu failed; %llu meshes, %llu with levels\n", static_cast<unsigned long long>(totals.models.load()),
                static_cast<unsigned long long>(totals.skipped.load()), static_cast<unsigned long long>(totals.failed.load()), static_cast<unsigned long long>(totals.meshes.load()),
                static_cast<unsigned long long>(totals.levelled.load()));
    if (totals.models > 0) {
        std::printf("triangles: %.1f million in the full meshes, %.1f million at the coarsest level (%.1f times fewer)\n", static_cast<double>(totals.trianglesBefore.load()) / 1e6,
                    static_cast<double>(totals.trianglesCoarsest.load()) / 1e6, static_cast<double>(totals.trianglesBefore.load()) / static_cast<double>(std::max<uint64_t>(totals.trianglesCoarsest.load(), 1)));
    }
    return totals.failed > 0 ? 1 : 0;
}
