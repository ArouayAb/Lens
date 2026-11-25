// Shows what the texture options do, using only the public Lens API.
//
//   lens_textures [--headless --screenshot FILE] [--mipmaps on|off] [--anisotropy N]
//
// The floor is a very fine black and white checker. Far away its cells are smaller than a pixel: without mipmaps it
// flickers and shows moire rings, with mipmaps it settles to grey, and anisotropic filtering keeps more detail at the slant.
// The two hearts are the same 16x16 pixel-art picture, the left one with a nearest filter (hard pixels) and the right
// one with a linear filter (blurred between pixels).
//
// Keys: 1 turns mipmaps on and off, 2 turns anisotropic filtering on and off. W A S D Q E, Shift and the right mouse
// button fly the camera (the FlyCamera script), Escape quits. The number keys are used because the letters belong to the camera.
#include <lens/lens.hpp>

#include <cstdlib>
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
    };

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
            else throw std::invalid_argument("Unknown option " + name);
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
            scene.create("Sun").setLight({.direction = {-0.3f, -0.6f, -1.0f}});
            showState();
        }

        // Call once per frame.
        void update()
        {
            const Lens::Input& input = engine_.input();
            if (input.wasPressed(Lens::Key::Escape)) engine_.requestQuit();
            if (input.wasPressed(Lens::Key::Num1)) mipmaps_ = !mipmaps_;
            if (input.wasPressed(Lens::Key::Num2)) anisotropic_ = !anisotropic_;
            if (input.wasPressed(Lens::Key::Num1) || input.wasPressed(Lens::Key::Num2)) {
                engine_.scene().setMesh(floor_, engine_.scene().meshRenderer(floor_).mesh, currentFloor());
                showState();
            }
        }

        [[nodiscard]] std::string status() const
        {
            return std::format("Textures | mipmaps {} | anisotropy {} | 1: mipmaps  2: anisotropy  Esc: quit", mipmaps_ ? "on" : "off",
                               anisotropic_ ? "on" : "off");
        }

    private:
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
        auto engine = Lens::Engine::create(config);

        Demo demo(*engine, options);
        std::cout << demo.status() << '\n';

        if (options.headless) {
            if (options.screenshot.empty()) throw std::invalid_argument("--headless needs --screenshot FILE");
            if (!engine->beginFrame()) throw Lens::Error("the engine stopped before the first frame");
            if (!engine->renderToFile({1280, 720}, options.screenshot.c_str())) throw Lens::Error(Lens::lastError());
            std::cout << "Wrote " << options.screenshot << '\n';
            return EXIT_SUCCESS;
        }

        engine->run([&](Lens::Engine&, double) { demo.update(); });
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
