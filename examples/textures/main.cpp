// Shows what the texture options do, using only the public Lens API.
//
//   lens_textures [--headless --screenshot FILE] [--mipmaps on|off] [--anisotropy N]
//                 [--msaa N] [--settings FILE] [--no-devtools] [--selftest]
//
// The settings file (F5 saves, F9 loads, and it is read at start) lives in your user settings folder by default:
// ~/Library/Application Support/Lens on macOS, $XDG_CONFIG_HOME/lens (or ~/.config/lens) on Linux, %APPDATA%/Lens on Windows.
//
// --selftest presses the keys below by itself (including the window modes, which briefly fill the screen) and exits.
//
// The floor is a very fine black and white checker. Far away its cells are smaller than a pixel: without mipmaps it
// flickers and shows moire rings, with mipmaps it settles to grey, and anisotropic filtering keeps more detail at the slant.
// The two hearts are the same 16x16 pixel-art picture, the left one with a nearest filter (hard pixels) and the right
// one with a linear filter (blurred between pixels).
//
// This is the testbed for the engine's graphics options: it grows with every one that is added.
//
// The developer tools are on in this testbed (use --no-devtools to see the game without them). While they are on, the engine shows the
// overlay, appends the list of controls below to the window title and lists them in the overlay, and these keys work; with the tools off
// the keys do nothing, like the overlay key. The game only declares its controls (Engine::setControlHints).
//
// Keys (the number keys are used because the letters belong to the camera):
//   1  mipmaps on/off, for the floor texture            2  anisotropy 16/off, for the floor texture
//   3  vsync: cycles through the modes this machine offers
//   4  window mode: windowed, borderless, fullscreen (macOS offers no exclusive fullscreen: borderless is native resolution)
//   5  anisotropy ceiling for every texture: 1, 4, 16 (a setting of the engine, not of a material)
//   6  size of the engine's overlay text: 0.75x, 1x, 1.5x, 2x
//   7  anti-aliasing (MSAA): cycles through the sample counts this GPU supports (1, 2, 4, 8)
//   8  the two coloured lights that circle in front of the hearts: on/off
//   9  debug shapes (the engine's debug drawing): the axes, a box around the hearts and a sphere around each light
//   F3 the engine's developer overlay (frame times, memory, counters)        Tab  print the statistics
//   F5 save the settings to the settings file                                  F9   load them again
//   W A S D Q E, Shift and the right mouse button fly the camera (the FlyCamera script). Escape quits.
#include <lens/lens.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>

namespace {

    const std::string textureDir = std::string(LENS_RESOURCE_DIR) + "/textures/";

    struct Options {
        bool headless = false;
        std::string screenshot;
        bool mipmaps = true;
        float anisotropy = 16.0f;
        int msaa = 0; // 0: from the settings
        std::string settingsFile; // empty: the per-user settings folder (see defaultSettingsFile)
        bool devtools = true;
        bool selftest = false;
    };

    // Where a game keeps the player's settings: the settings folder of the user, not the folder the program was started
    // from. The engine does not choose this (it only reads and writes the file it is given); that is the game's job.
    std::string defaultSettingsFile()
    {
        namespace fs = std::filesystem;
        const auto fromEnvironment = [](const char* name) { const char* value = std::getenv(name); return value != nullptr ? fs::path(value) : fs::path(); };

        fs::path folder;
#if defined(_WIN32)
        folder = fromEnvironment("APPDATA") / "Lens";
#elif defined(__APPLE__)
        folder = fromEnvironment("HOME") / "Library" / "Application Support" / "Lens";
#else
        const fs::path config = fromEnvironment("XDG_CONFIG_HOME");
        folder = !config.empty() ? config / "lens" : fromEnvironment("HOME") / ".config" / "lens";
#endif
        std::error_code error;
        fs::create_directories(folder, error); // if this fails, saving reports it; loading just finds no file
        return (folder / "lens_textures_settings.json").string();
    }

    Options parseOptions(int argc, char** argv)
    {
        Options options;
        for (int i = 1; i < argc; ++i) {
            const std::string name = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument(name + " needs a value");
                return argv[++i];
            };
            if (name == "--headless") options.headless = true;
            else if (name == "--screenshot") options.screenshot = value();
            else if (name == "--mipmaps") options.mipmaps = value() != "off";
            else if (name == "--anisotropy") options.anisotropy = std::stof(value());
            else if (name == "--msaa") options.msaa = std::stoi(value());
            else if (name == "--settings") options.settingsFile = value();
            else if (name == "--no-devtools") options.devtools = false;
            else if (name == "--selftest") options.selftest = true;
            else throw std::invalid_argument("Unknown option " + name);
        }
        if (options.settingsFile.empty()) {
            if (options.selftest) { // a test must not read or overwrite the player's own settings, and starts from the defaults every time
                options.settingsFile = (std::filesystem::temp_directory_path() / "lens_textures_selftest_settings.json").string();
                std::filesystem::remove(options.settingsFile);
            } else {
                options.settingsFile = defaultSettingsFile();
            }
        }
        return options;
    }

    Lens::MaterialHandle load(Lens::Assets& assets, const std::string& file, const char* name, const Lens::TextureOptions& options)
    {
        const Lens::MaterialHandle material = assets.loadMaterial((textureDir + file).c_str(), name, options);
        if (!material.valid()) throw Lens::Error(Lens::lastError());
        return material;
    }

    // A flat square on the ground whose picture repeats `repeats` times in each direction.
    Lens::MeshData groundQuad(float halfSize, float repeats)
    {
        const Lens::Vec3 up{0.0f, 1.0f, 0.0f};
        Lens::MeshData quad;
        quad.vertices = {{{-halfSize, 0.0f, halfSize}, up, {0.0f, repeats}}, {{halfSize, 0.0f, halfSize}, up, {repeats, repeats}},
                         {{halfSize, 0.0f, -halfSize}, up, {repeats, 0.0f}}, {{-halfSize, 0.0f, -halfSize}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        return quad;
    }

    // A square standing upright, facing the camera (+Z), with the picture shown once.
    Lens::MeshData uprightQuad(float halfSize)
    {
        const Lens::Vec3 toCamera{0.0f, 0.0f, 1.0f};
        Lens::MeshData quad;
        quad.vertices = {{{-halfSize, -halfSize, 0.0f}, toCamera, {0.0f, 1.0f}}, {{halfSize, -halfSize, 0.0f}, toCamera, {1.0f, 1.0f}},
                         {{halfSize, halfSize, 0.0f}, toCamera, {1.0f, 0.0f}}, {{-halfSize, halfSize, 0.0f}, toCamera, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        return quad;
    }

    // A normal map made in code: round bumps in a 4x4 pattern. Each pixel stores the direction the surface faces (x, y, z mapped from -1..1
    // to 0..255), worked out from how steeply the height changes next to it.
    Lens::ImageData bumpyNormalMap(uint32_t size = 128, float strength = 3.0f)
    {
        constexpr float pi = 3.14159265f;
        const auto height = [&](int x, int y) {
            const float u = static_cast<float>((x % static_cast<int>(size)) + static_cast<int>(size)) / static_cast<float>(size);
            const float v = static_cast<float>((y % static_cast<int>(size)) + static_cast<int>(size)) / static_cast<float>(size);
            return std::sin(u * 8.0f * pi) * std::sin(v * 8.0f * pi) * 0.5f;
        };
        Lens::ImageData image{size, size, std::vector<uint8_t>(static_cast<size_t>(size) * size * 4)};
        for (uint32_t y = 0; y < size; ++y) {
            for (uint32_t x = 0; x < size; ++x) {
                const int ix = static_cast<int>(x);
                const int iy = static_cast<int>(y);
                // The picture's y grows downwards and the normal map's green is "up in the picture", so the slope along y is flipped.
                const Lens::Vec3 normal = Lens::normalize(Lens::Vec3{(height(ix - 1, iy) - height(ix + 1, iy)) * strength,
                                                                     (height(ix, iy + 1) - height(ix, iy - 1)) * strength, 1.0f});
                const size_t offset = (static_cast<size_t>(y) * size + x) * 4;
                image.pixels[offset + 0] = static_cast<uint8_t>(std::lround((normal.x * 0.5f + 0.5f) * 255.0f));
                image.pixels[offset + 1] = static_cast<uint8_t>(std::lround((normal.y * 0.5f + 0.5f) * 255.0f));
                image.pixels[offset + 2] = static_cast<uint8_t>(std::lround((normal.z * 0.5f + 0.5f) * 255.0f));
                image.pixels[offset + 3] = 255;
            }
        }
        return image;
    }

    // Physically based materials, side by side: on the left two rows of spheres from mirror-smooth to rough, plastic above and gold below
    // (the highlight of a metal is tinted, a plastic one is white); on the right a bumpy stone (a normal map made in code), a lamp that glows by
    // itself, and a pane of glass in front of a red ball.
    void addMaterialShowcase(Lens::Engine& engine)
    {
        Lens::Assets& assets = engine.assets();
        Lens::Scene& scene = engine.scene();
        const Lens::MeshHandle ball = assets.createMesh(Lens::makeSphere(0.38f, 48, 24), "showcase.ball");
        if (!ball.valid()) throw Lens::Error(Lens::lastError());

        const auto place = [&](const char* name, Lens::MeshHandle mesh, Lens::MaterialHandle material, const Lens::Vec3& at, const Lens::Vec3& scale = Lens::Vec3{1.0f}) {
            const Lens::Entity entity = scene.create(name).setMesh(mesh, material);
            scene.transform(entity).position = at;
            scene.transform(entity).scale = scale;
        };
        const auto make = [&](const Lens::MaterialDesc& desc) {
            const Lens::MaterialHandle handle = assets.createMaterial(desc);
            if (!handle.valid()) throw Lens::Error(Lens::lastError());
            return handle;
        };

        for (int i = 0; i < 5; ++i) {
            const float roughness = 0.05f + 0.225f * static_cast<float>(i);
            const float x = -7.5f + 0.85f * static_cast<float>(i);
            Lens::MaterialDesc plastic;
            plastic.baseColor = Lens::Color::fromHex(0xC8321E).toLinear();
            plastic.roughness = roughness;
            place("Plastic ball", ball, make(plastic), {x, 1.5f, 3.0f});
            Lens::MaterialDesc gold;
            gold.baseColor = Lens::Color::fromHex(0xFFC93C).toLinear();
            gold.metallic = 1.0f;
            gold.roughness = roughness;
            place("Gold ball", ball, make(gold), {x, 0.5f, 3.0f});
        }

        Lens::MaterialDesc stone;
        stone.baseColor = Lens::Color::fromHex(0x8A8F98).toLinear();
        stone.roughness = 0.55f;
        stone.normalTexture = assets.createTexture(bumpyNormalMap(), Lens::ColorSpace::Linear, "showcase.bumps");
        place("Bumpy ball", ball, make(stone), {4.9f, 1.0f, 3.0f}, Lens::Vec3{1.4f});

        Lens::MaterialDesc lamp;
        lamp.baseColor = Lens::Color{0.05f, 0.05f, 0.05f};
        lamp.emissive = {2.2f, 0.9f, 0.2f, 1.0f};
        place("Glowing ball", ball, make(lamp), {6.0f, 0.4f, 3.0f});

        Lens::MaterialDesc red;
        red.baseColor = Lens::Color::fromHex(0xE63946).toLinear();
        red.roughness = 0.4f;
        place("Red ball", ball, make(red), {7.0f, 0.8f, 2.0f}, Lens::Vec3{1.4f});
        Lens::MaterialDesc glass;
        glass.baseColor = {0.55f, 0.75f, 1.0f, 0.35f};
        glass.roughness = 0.1f;
        glass.alphaMode = Lens::AlphaMode::Blend;
        glass.doubleSided = true;
        place("Glass", assets.cube(), make(glass), {7.0f, 0.9f, 3.4f}, {1.4f, 1.8f, 0.05f});
    }

    // A light that moves in a circle around a point, to show what lights do to everything near them.
    class OrbitingLight final : public Lens::Script {
    public:
        OrbitingLight(Lens::Vec3 center, float radius, float speed, float phase) : center_(center), radius_(radius), speed_(speed), phase_(phase) {}

        void onUpdate(Lens::ScriptContext& context) override
        {
            const float angle = static_cast<float>(context.time) * speed_ + phase_;
            context.transform().position = center_ + Lens::Vec3{std::cos(angle) * radius_, 0.0f, std::sin(angle) * radius_};
        }

    private:
        Lens::Vec3 center_;
        float radius_;
        float speed_;
        float phase_;
    };

    // The scene and the four floor materials (mipmaps on/off x anisotropy on/off) that the keys switch between.
    class Demo {
    public:
        Demo(Lens::Engine& engine, const Options& options) : engine_(engine), mipmaps_(options.mipmaps), anisotropic_(options.anisotropy > 1.0f)
        {
            Lens::Assets& assets = engine.assets();
            for (int mips = 0; mips < 2; ++mips) {
                for (int aniso = 0; aniso < 2; ++aniso) {
                    Lens::TextureOptions floorOptions;
                    floorOptions.mipmaps = mips == 1;
                    floorOptions.anisotropy = aniso == 1 ? std::max(options.anisotropy, 2.0f) : 1.0f;
                    const std::string name = std::format("floor.mips{}.aniso{}", mips, aniso);
                    floorMaterials_[mips][aniso] = load(assets, "fine_checker.png", name.c_str(), floorOptions);
                }
            }

            Lens::TextureOptions crisp;
            crisp.mipmaps = false;
            crisp.filter = Lens::TextureFilter::Nearest;
            crisp.wrapU = crisp.wrapV = Lens::TextureWrap::Clamp;
            Lens::TextureOptions smooth = crisp;
            smooth.filter = Lens::TextureFilter::Linear;

            // One repeat of the 32x32 picture is 0.6 units: a cell is 0.0375 units, about a pixel 16 units away.
            const Lens::MeshHandle ground = assets.createMesh(groundQuad(30.0f, 100.0f), "ground");
            const Lens::MeshHandle heart = assets.createMesh(uprightQuad(1.2f), "heart");
            if (!ground.valid() || !heart.valid()) throw Lens::Error(Lens::lastError());

            Lens::Scene& scene = engine.scene();
            floor_ = scene.create("Floor").setMesh(ground, currentFloor());
            const Lens::Entity left = scene.create("Heart (nearest)").setMesh(heart, load(assets, "pixel_heart.png", "heart.nearest", crisp));
            const Lens::Entity right = scene.create("Heart (linear)").setMesh(heart, load(assets, "pixel_heart.png", "heart.linear", smooth));
            scene.transform(left).position = {-1.6f, 1.3f, 6.0f};
            scene.transform(right).position = {1.6f, 1.3f, 6.0f};

            const Lens::Entity camera = scene.create("Camera").setCamera();
            scene.transform(camera).position = {0.0f, 1.0f, 12.0f}; // looks down -Z, along the floor, at the hearts
            scene.setActiveCamera(camera);
            scene.addScript(camera, "FlyCamera");
            // A dimmer sun and less ambient light than the default, so that the lights below show.
            scene.create("Sun").setLight({.direction = {-0.3f, -0.6f, -1.0f}, .color = {1.0f, 0.97f, 0.9f}, .intensity = 0.45f});
            scene.setAmbient({0.12f, 0.12f, 0.16f});

            // Two coloured point lights circling in front of the hearts and over the floor.
            const Lens::Vec3 center{0.0f, 1.3f, 8.0f};
            red_ = scene.create("Red light").setPointLight({.color = {1.0f, 0.15f, 0.1f}, .intensity = 6.0f, .radius = 7.0f});
            blue_ = scene.create("Blue light").setPointLight({.color = {0.15f, 0.35f, 1.0f}, .intensity = 6.0f, .radius = 7.0f});
            scene.addScript<OrbitingLight>(red_, center, 3.5f, 0.9f, 0.0f);
            scene.addScript<OrbitingLight>(blue_, center, 3.5f, 0.9f, 3.14159f);

            addMaterialShowcase(engine);

            // The engine lists these (and its own overlay key) in the title bar and the overlay while the developer tools are on.
            const Lens::ControlHint hints[] = {
                {"1", "mipmaps"}, {"2", "floor aniso"}, {"3", "vsync"}, {"4", "window mode"}, {"5", "aniso ceiling"}, {"6", "overlay size"}, {"7", "msaa"}, {"8", "lights"}, {"9", "debug shapes"},
                {"Tab", "print stats"}, {"F5", "save"}, {"F9", "load"}, {"W A S D Q E", "fly"}, {"Esc", "quit"},
            };
            engine.setControlHints(hints);
            showState();
        }

        // The engine's debug drawing, for one frame at a time: call it every frame. Shown only while the developer tools and the
        // debugDraw setting are on (key 9).
        void drawDebugShapes()
        {
            Lens::DebugDraw& debug = engine_.debug();
            if (!debug.enabled()) return;
            Lens::Transform origin;
            debug.axes(origin, 2.0f);
            debug.boxBetween({-2.9f, 0.0f, 5.9f}, {2.9f, 2.5f, 6.1f}, Lens::Color::fromHex(0x66CCFF)); // around the hearts
            for (const Lens::Entity light : {red_, blue_}) {
                const Lens::PointLight lamp = engine_.scene().pointLight(light);
                debug.sphere(engine_.scene().transform(light).position, 0.25f, lamp.intensity > 0.0f ? lamp.color : Lens::Color::fromHex(0x555555));
            }
        }

        // Call once per frame. The engine only provides the mechanism (apply, limit, save, load); which key does what is
        // decided here, in the game.
        void update()
        {
            const Lens::Input& input = engine_.input();
            if (input.wasPressed(Lens::Key::Escape)) engine_.requestQuit();
            if (!engine_.settings().developer.enabled) return; // the rest are developer shortcuts
            drawDebugShapes();

            bool changed = false;
            if (input.wasPressed(Lens::Key::Num1)) { mipmaps_ = !mipmaps_; changed = true; }
            if (input.wasPressed(Lens::Key::Num2)) { anisotropic_ = !anisotropic_; changed = true; }
            if (changed) {
                engine_.scene().setMesh(floor_, engine_.scene().meshRenderer(floor_).mesh, currentFloor());
            }

            Lens::EngineSettings settings = engine_.settings();
            bool settingsChanged = false;
            if (input.wasPressed(Lens::Key::Num3)) {
                settings.graphics.vsync = Lens::nextVsyncMode(engine_.capabilities(), settings.graphics.vsync);
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::Num4)) {
                settings.graphics.windowMode = Lens::nextWindowMode(engine_.capabilities(), settings.graphics.windowMode);
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::Num5)) {
                settings.graphics.anisotropy = nextCeiling(settings.graphics.anisotropy);
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::Num6)) {
                settings.developer.overlayScale = nextOverlayScale(settings.developer.overlayScale);
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::Num8)) {
                lightsOn_ = !lightsOn_;
                for (const Lens::Entity light : {red_, blue_}) {
                    Lens::PointLight lamp = engine_.scene().pointLight(light);
                    lamp.intensity = lightsOn_ ? 6.0f : 0.0f;
                    engine_.scene().setPointLight(light, lamp);
                }
                changed = true;
            }
            if (input.wasPressed(Lens::Key::Num9)) {
                settings.developer.debugDraw = !settings.developer.debugDraw;
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::Num7)) {
                settings.graphics.msaa = Lens::nextMsaaSamples(engine_.capabilities(), settings.graphics.msaa);
                settingsChanged = true;
            }
            if (input.wasPressed(Lens::Key::F9)) {
                if (Lens::loadSettings(settingsFile_.c_str(), &settings)) {
                    std::cout << "Loaded " << settingsFile_ << '\n';
                    settingsChanged = true;
                } else {
                    std::cerr << Lens::lastError() << '\n';
                }
            }
            if (settingsChanged) {
                const Lens::ApplyResult result = engine_.applySettings(settings);
                if (result.adjusted) std::cout << "The machine cannot do all of that; the settings were adjusted.\n";
                changed = true;
            }
            if (input.wasPressed(Lens::Key::F5)) {
                if (Lens::saveSettings(engine_.settings(), settingsFile_.c_str())) std::cout << "Saved " << settingsFile_ << '\n';
                else std::cerr << Lens::lastError() << '\n';
            }
            if (input.wasPressed(Lens::Key::Tab)) printStats();
            if (changed) showState();
        }

        void setSettingsFile(const std::string& path) { settingsFile_ = path; }

        [[nodiscard]] std::string status() const
        {
            const Lens::GraphicsSettings& graphics = engine_.settings().graphics;
            const char* vsync = graphics.vsync == Lens::VsyncMode::Off ? "off" : (graphics.vsync == Lens::VsyncMode::On ? "on" : "low latency");
            const char* window = graphics.windowMode == Lens::WindowMode::Windowed ? "windowed"
                                 : (graphics.windowMode == Lens::WindowMode::Borderless ? "borderless" : "fullscreen");
            // The engine adds the list of controls after this while the developer tools are on.
            return std::format("Textures | mipmaps {} | floor aniso {} | ceiling {} | msaa {}x | lights {} | vsync {} | {}", mipmaps_ ? "on" : "off",
                               anisotropic_ ? "on" : "off", graphics.anisotropy, graphics.msaa, lightsOn_ ? "on" : "off", vsync, window);
        }

        void printStats() const
        {
            const Lens::EngineStats& stats = engine_.stats();
            std::printf("frame %llu: %.1f fps (avg %.2f ms, min %.2f, max %.2f, 1%% low %.2f)\n", static_cast<unsigned long long>(stats.frame),
                        stats.fps, stats.frameTime.average, stats.frameTime.minimum, stats.frameTime.maximum, stats.frameTime.onePercentLow);
            std::printf("  cpu ms: events %.2f scripts %.2f acquire %.2f record %.2f present %.2f\n", stats.stages.events, stats.stages.scripts,
                        stats.stages.acquire, stats.stages.record, stats.stages.present);
            std::printf("  draws %u, triangles %llu, entities %u, meshes %u, materials %u\n", stats.drawCalls,
                        static_cast<unsigned long long>(stats.triangles), stats.entities, stats.meshes, stats.materials);
            std::printf("  gpu memory %.1f MB of %.1f MB (meshes %.2f MB, textures %.2f MB), process %.1f MB, cpu %.2f cores\n",
                        static_cast<double>(stats.memory.gpuUsed) / 1048576.0, static_cast<double>(stats.memory.gpuBudget) / 1048576.0,
                        static_cast<double>(stats.memory.meshBytes) / 1048576.0, static_cast<double>(stats.memory.textureBytes) / 1048576.0,
                        static_cast<double>(stats.memory.process) / 1048576.0, stats.cpuLoad);
        }

    private:
        // 1 -> 4 -> 16 -> 1 (the engine limits it to what the GPU supports).
        static float nextCeiling(float current)
        {
            if (current < 4.0f) return 4.0f;
            if (current < 16.0f) return 16.0f;
            return 1.0f;
        }

        // 0.75 -> 1 -> 1.5 -> 2 -> 0.75
        static float nextOverlayScale(float current)
        {
            for (const float step : {0.75f, 1.0f, 1.5f, 2.0f}) {
                if (step > current + 0.001f) return step;
            }
            return 0.75f;
        }

        [[nodiscard]] Lens::MaterialHandle currentFloor() const { return floorMaterials_[mipmaps_ ? 1 : 0][anisotropic_ ? 1 : 0]; }

        void showState() const
        {
            if (Lens::Window* window = engine_.window()) window->setTitle(status().c_str());
        }

        Lens::Engine& engine_;
        bool mipmaps_;
        bool anisotropic_;
        Lens::MaterialHandle floorMaterials_[2][2];
        Lens::Entity floor_;
        Lens::Entity red_;
        Lens::Entity blue_;
        bool lightsOn_{true};
        std::string settingsFile_;
    };

} // namespace

int main(int argc, char** argv)
{
    try {
        const Options options = parseOptions(argc, argv);

        Lens::EngineConfig config;
        config.title = "Textures";
        config.headless = options.headless;
        config.useFixedTime = options.headless;
        config.settings.developer.enabled = options.devtools;
        if (!options.headless) {
            // Start from the saved settings if there are any (a missing file is fine: the defaults are used).
            if (Lens::loadSettings(options.settingsFile.c_str(), &config.settings)) std::cout << "Loaded " << options.settingsFile << '\n';
            config.settings.developer.enabled = options.devtools; // the command line has the last word
        }
        if (options.msaa > 0) config.settings.graphics.msaa = options.msaa;
        auto engine = Lens::Engine::create(config);

        Demo demo(*engine, options);
        demo.setSettingsFile(options.settingsFile);
        std::cout << demo.status() << '\n';

        if (options.headless) {
            if (options.screenshot.empty()) throw std::invalid_argument("--headless needs --screenshot FILE");
            // A few frames first, so the statistics (and the overlay) have something to show.
            for (int frame = 0; frame < 30; ++frame) {
                if (!engine->beginFrame()) throw Lens::Error("the engine stopped before the first frame");
                engine->endFrame();
            }
            if (!engine->renderToFile({1280, 720}, options.screenshot.c_str())) throw Lens::Error(Lens::lastError());
            std::cout << "Wrote " << options.screenshot << '\n';
            return EXIT_SUCCESS;
        }

        // The self test presses keys at fixed frames by feeding the engine's input, exactly as the window would.
        struct ScriptedKey {
            long long frame;
            Lens::Key key;
        };
        const ScriptedKey script[] = {
            {20, Lens::Key::Num3}, {40, Lens::Key::Num3},   // vsync through the modes
            {60, Lens::Key::Num5}, {80, Lens::Key::Num5},   // anisotropy ceiling 16 -> 1 -> 4
            {90, Lens::Key::Num6}, {100, Lens::Key::Num6},  // overlay text size
            {105, Lens::Key::Num7}, {112, Lens::Key::Num7}, {119, Lens::Key::Num7}, // anti-aliasing through the counts
            {123, Lens::Key::Num8}, {130, Lens::Key::Num8},                         // the lights off and on
            {133, Lens::Key::Num9}, {140, Lens::Key::Num9},                         // the debug shapes off and on
            {100, Lens::Key::Num1}, {110, Lens::Key::Num2}, // the floor's own options
            {120, Lens::Key::F3}, {135, Lens::Key::F3},     // the engine's overlay off and on
            {150, Lens::Key::Num4}, {200, Lens::Key::Num4}, {250, Lens::Key::Num4}, // borderless, fullscreen, windowed
            {280, Lens::Key::F5}, {290, Lens::Key::Num3}, {300, Lens::Key::F9},    // save, change, load
            {310, Lens::Key::Tab},
        };
        long long frame = 0;
        engine->run([&](Lens::Engine& running, double) {
            if (options.selftest) {
                for (const ScriptedKey& step : script) {
                    if (step.frame == frame) running.inputSink().keyEvent(step.key, true);
                    if (step.frame + 1 == frame) running.inputSink().keyEvent(step.key, false);
                }
                if (frame >= 340) running.requestQuit();
            }
            ++frame;
            demo.update();
        });
        if (options.selftest) {
            std::cout << "Selftest finished: " << demo.status() << '\n';
            if (Lens::Window* window = engine->window()) std::cout << "Window title: " << window->title() << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
