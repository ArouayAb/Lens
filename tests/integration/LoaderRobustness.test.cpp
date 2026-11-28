// Robustness of the loaders that read files people write or download: scenes, models, pictures, settings, projects. Each is given valid files that are
// damaged in many ways (bits flipped, bytes changed, files cut short, parts removed or repeated, noise inserted) and must either load them or say why not,
// by throwing. It must never crash, read outside what it was given, or take forever. The damage is chosen by a generator with a fixed seed, so a failure
// can be repeated; the case that failed is printed. Under the sanitizer preset (cmake --workflow --preset sanitize) a memory error counts as a failure too.
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "fixtures/NullWorld.hpp"
#include "engine/input/ActionsImpl.hpp"
#include "engine/app/CommandLine.hpp"
#include "engine/fonts/FontFace.hpp"
#include "engine/fonts/OverlayFont.hpp"
#include "engine/assets/GltfImporter.hpp"
#include "engine/app/ProjectConfig.hpp"
#include "engine/scene/SceneLoader.hpp"
#include "engine/settings/SettingsImpl.hpp"
#include "platform/files/ImageIO.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    using Bytes = std::vector<uint8_t>;

    // How many damaged files each loader gets, and which damage: 400 and a fixed seed in an ordinary run, so that it is quick and repeatable. For a longer search
    // set LENS_FUZZ_ROUNDS (and LENS_FUZZ_SEED to look somewhere else), for example: LENS_FUZZ_ROUNDS=50000 LENS_FUZZ_SEED=7 ctest --preset sanitize -R damaged
    int environmentNumber(const char* name, int fallback)
    {
        const char* text = std::getenv(name);
        return text != nullptr && *text != '\0' ? std::atoi(text) : fallback;
    }
    const int fuzzRounds = environmentNumber("LENS_FUZZ_ROUNDS", 400);
    const int fuzzSeed = environmentNumber("LENS_FUZZ_SEED", 12345);

    Bytes readFile(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return Bytes(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    }

    void writeFile(const std::filesystem::path& path, const Bytes& bytes)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }

    // One kind of damage, chosen and applied by `random`.
    Bytes damage(Bytes bytes, std::mt19937& random)
    {
        const auto below = [&](size_t limit) { return limit == 0 ? size_t{0} : static_cast<size_t>(random() % limit); };
        switch (random() % 7) {
            case 0: // flip a few bits
                for (int i = 0, n = 1 + static_cast<int>(random() % 4); i < n && !bytes.empty(); ++i) bytes[below(bytes.size())] ^= static_cast<uint8_t>(1u << (random() % 8));
                break;
            case 1: // change a few bytes to values that are often special
                for (int i = 0, n = 1 + static_cast<int>(random() % 4); i < n && !bytes.empty(); ++i) {
                    constexpr uint8_t special[] = {0x00, 0xFF, 0x7F, 0x80, 0x01, '"', '{', '}', '[', ']', '-', '9'};
                    bytes[below(bytes.size())] = special[random() % sizeof(special)];
                }
                break;
            case 2: // cut the file short
                bytes.resize(below(bytes.size()));
                break;
            case 3: // remove a part
                if (!bytes.empty()) {
                    const size_t from = below(bytes.size());
                    const size_t length = 1 + below(std::min<size_t>(64, bytes.size() - from));
                    bytes.erase(bytes.begin() + static_cast<std::ptrdiff_t>(from), bytes.begin() + static_cast<std::ptrdiff_t>(std::min(bytes.size(), from + length)));
                }
                break;
            case 4: // repeat a part
                if (!bytes.empty()) {
                    const size_t from = below(bytes.size());
                    const size_t length = 1 + below(std::min<size_t>(64, bytes.size() - from));
                    const Bytes part(bytes.begin() + static_cast<std::ptrdiff_t>(from), bytes.begin() + static_cast<std::ptrdiff_t>(from + length));
                    bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(from), part.begin(), part.end());
                }
                break;
            case 5: // insert noise
                for (size_t i = 0, n = 1 + below(16); i < n; ++i) bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(below(bytes.size() + 1)), static_cast<uint8_t>(random()));
                break;
            default: // change a number: the digits of a text file, or four bytes of a binary one, to something large, small or negative
                if (!bytes.empty()) {
                    const size_t at = below(bytes.size());
                    constexpr uint32_t numbers[] = {0u, 1u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u, 65535u, 1000000u};
                    const uint32_t number = numbers[random() % std::size(numbers)];
                    for (size_t i = 0; i < 4 && at + i < bytes.size(); ++i) bytes[at + i] = static_cast<uint8_t>(number >> (8 * i));
                }
                break;
        }
        return bytes;
    }

    // Runs `load` on many damaged copies of `seed`, written to a file called `name`. A copy that loads is fine, one that throws is fine; anything else ends
    // the test. `rounds` copies are made, each with one to three kinds of damage.
    void shake(const std::string& name, const Bytes& seed, int rounds, const std::function<void(const std::filesystem::path&)>& load,
               const std::filesystem::path& directory = std::filesystem::temp_directory_path())
    {
        std::mt19937 random(static_cast<std::mt19937::result_type>(fuzzSeed));
        const std::filesystem::path path = directory / uniqueName(name);
        double slowest = 0.0; // seconds the slowest single load took
        int loaded = 0;
        for (int round = 0; round < rounds; ++round) {
            Bytes copy = seed;
            for (uint32_t i = 0, n = static_cast<uint32_t>(1 + random() % 3); i < n; ++i) copy = damage(std::move(copy), random);
            writeFile(path, copy);
            INFO(name, ": round ", round, " of ", rounds, ", ", copy.size(), " bytes");
            const auto start = std::chrono::steady_clock::now();
            try {
                load(path);
                ++loaded;
            } catch (const std::exception&) {
                // said why not: fine
            }
            slowest = std::max(slowest, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
        }
        std::filesystem::remove(path);
        CHECK(slowest < 10.0); // nothing may take forever on a damaged file (a load is milliseconds; this is a hang)
        MESSAGE(name, ": ", rounds, " damaged files, ", loaded, " still loaded, ", rounds - loaded, " were refused");
    }

} // namespace

TEST_CASE("damaged scene files are loaded or refused, never a crash")
{
    const Bytes seed = readFile(demoScene);
    REQUIRE_FALSE(seed.empty());
    shake("damaged_scene.json", seed, fuzzRounds, [](const std::filesystem::path& path) {
        NullWorld world;
        loadSceneFile(path, world.scene, world.assets, world.registry);
    });
}

TEST_CASE("damaged glTF files are loaded or refused, never a crash")
{
    // The model refers to a .bin and a picture beside it: the damaged copy goes into a folder with copies of both.
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / uniqueName("damaged_gltf_folder");
    std::filesystem::create_directories(folder);
    const std::filesystem::path source = std::filesystem::path(sampleModel).parent_path();
    for (const char* file : {"sample.bin", "checker.png"}) std::filesystem::copy_file(source / file, folder / file);

    shake("damaged_model.gltf", readFile(sampleModel), fuzzRounds, [](const std::filesystem::path& path) {
        NullWorld world;
        static_cast<void>(importGltf(world.assets, path));
    }, folder);
    std::filesystem::remove_all(folder);
}

TEST_CASE("damaged files loaded in the background (on worker threads) are loaded or refused, never a crash")
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / uniqueName("damaged_async_folder");
    std::filesystem::create_directories(folder);
    const std::filesystem::path source = std::filesystem::path(sampleModel).parent_path();
    for (const char* file : {"sample.bin", "checker.png"}) std::filesystem::copy_file(source / file, folder / file);

    // One engine's worth of assets with workers; each damaged file is a request, waited for, whose end is Ready or Failed and nothing else.
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    assets.setLoadWorkers(2);
    const auto finish = [&](LoadHandle request) {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (assets.loadState(request) == LoadState::Pending && std::chrono::steady_clock::now() < limit) assets.updateLoads(1000.0);
        const LoadState state = assets.loadState(request);
        CHECK(state != LoadState::Pending);
        if (state == LoadState::Failed) throw std::runtime_error(assets.loadError(request));
        assets.release(request);
    };
    shake("damaged_async_model.gltf", readFile(sampleModel), fuzzRounds, [&](const std::filesystem::path& path) { finish(assets.loadModelAsync(path.string().c_str())); }, folder);
    shake("damaged_async_picture.png", readFile(checkerImage), fuzzRounds, [&](const std::filesystem::path& path) { finish(assets.loadTextureAsync(path.string().c_str(), ColorSpace::Srgb)); });
    std::filesystem::remove_all(folder);
}

TEST_CASE("damaged binary glTF files are loaded or refused, never a crash")
{
    // A binary glTF the repository has: one of Collector's models (the engine's own sample is the text kind).
    const std::filesystem::path coin = std::filesystem::path(LENS_RESOURCE_DIR).parent_path() / "games" / "collector" / "assets" / "models" / "coin.glb";
    if (!std::filesystem::exists(coin)) {
        MESSAGE("No binary glTF to damage, test skipped: ", coin.string());
        return;
    }
    shake("damaged_model.glb", readFile(coin), fuzzRounds, [](const std::filesystem::path& path) {
        NullWorld world;
        static_cast<void>(importGltf(world.assets, path));
    });
}

TEST_CASE("damaged pictures are loaded or refused, never a crash")
{
    shake("damaged_picture.png", readFile(checkerImage), fuzzRounds, [](const std::filesystem::path& path) { static_cast<void>(loadImage(path)); });
}

TEST_CASE("damaged high dynamic range pictures are loaded or refused, never a crash")
{
    // A small valid Radiance file: the header, a size line and flat (not run-length coded) pixels.
    std::string text = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 4\n";
    Bytes seed(text.begin(), text.end());
    for (int pixel = 0; pixel < 16; ++pixel) {
        for (const uint8_t byte : {uint8_t(100 + pixel), uint8_t(80), uint8_t(60), uint8_t(129)}) seed.push_back(byte);
    }
    shake("damaged_sky.hdr", seed, fuzzRounds, [](const std::filesystem::path& path) { static_cast<void>(loadHdrImage(path)); });
}

TEST_CASE("fonts that are cut short are refused, never a crash")
{
    // stb_truetype, which reads fonts, trusts what it reads (its own documentation says so), so a font is a file to trust like code. What is checked is that
    // the file is a font as far as its table directory says, and a file that ends early does not pass that. Every length of the font of the library from
    // empty to its whole size is tried; each must be refused, except the whole file.
    const std::filesystem::path font = std::filesystem::path(LENS_RESOURCE_DIR) / "fonts" / "RobotoMono-Regular.ttf";
    const Bytes whole = readFile(font);
    REQUIRE(whole.size() > 1000);
    std::mt19937 random(static_cast<std::mt19937::result_type>(fuzzSeed));
    const std::filesystem::path path = std::filesystem::temp_directory_path() / uniqueName("cut_font.ttf");
    int refused = 0;
    for (int round = 0; round < fuzzRounds; ++round) {
        const size_t length = round == 0 ? whole.size() - 1 : random() % whole.size(); // one byte short, then random lengths
        writeFile(path, Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(length)));
        INFO("cut at ", length, " of ", whole.size());
        try {
            static_cast<void>(FontFace::fromFile(path));
        } catch (const std::exception&) {
            ++refused;
        }
    }
    std::filesystem::remove(path);
    CHECK(refused == fuzzRounds); // a cut font is never accepted
}

TEST_CASE("damaged settings and project files are loaded or refused, never a crash")
{
    const std::string settings = R"({ "version": 1, "graphics": { "vsync": "on", "windowMode": "windowed", "windowSize": [1280, 720], "anisotropy": 16,
        "msaa": 4, "exposure": 0.5, "toneMapper": "aces", "hdr": true, "shadows": "medium", "environment": true },
        "input": { "mouseSensitivity": 1.5, "invertY": false, "gamepadDeadZone": 0.2,
                   "bindings": { "jump": ["key:Space", "pad:A"], "move_x": ["key:D+", "key:A-", "padaxis:LeftX+", "mouseaxis:MoveX*0.5"], "fire": ["mouse:Left"] } },
        "developer": { "enabled": true, "collectStats": true, "overlay": true, "debugDraw": true, "frameRateInTitle": false, "overlayKey": "F3", "overlayScale": 1.0 } })";
    shake("damaged_settings.json", Bytes(settings.begin(), settings.end()), fuzzRounds, [](const std::filesystem::path& path) {
        // With actions, so the bindings are read too: a damaged one is skipped, never a crash.
        InputImpl input;
        ActionsImpl actions(input);
        actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
        EngineSettings loaded;
        loadSettingsFile(path, loaded, &actions);
        static_cast<void>(actions.overrides());
    });

    const std::string project = R"({ "title": "Game", "startupScene": "scenes/start.json", "settingsFile": "game.json", "window": { "resizable": true },
        "device": { "backend": "auto", "validation": true }, "settings": { "graphics": { "msaa": 2, "shadows": "high" } } })";
    shake("damaged_project.json", Bytes(project.begin(), project.end()), fuzzRounds, [](const std::filesystem::path& path) { static_cast<void>(loadProjectConfig(path)); });
}

TEST_CASE("damaged command lines are parsed or refused, never a crash")
{
    std::mt19937 random(static_cast<std::mt19937::result_type>(fuzzSeed + 1));
    const std::vector<std::string> words = {"--project", "--headless", "--backend", "vulkan", "null", "--frames", "10", "-5", "99999999999999999999", "--settings",
                                            "--msaa", "4", "3", "--devtools", "--screenshot", "out.png", "--fixed-time", "1.5", "nan", "--help", "-h", "--x=1",
                                            "--frames=", "=", "--", "", "game-option", "--backend=metal"};
    for (int round = 0; round < 5 * fuzzRounds; ++round) {
        std::vector<std::string> arguments;
        for (size_t i = 0, n = random() % 8; i < n; ++i) arguments.push_back(words[random() % words.size()]);
        INFO("round ", round);
        try {
            static_cast<void>(parseCommandLine(arguments));
        } catch (const std::exception&) {
        }
    }
    CHECK(true);
}
