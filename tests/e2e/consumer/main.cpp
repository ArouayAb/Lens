// What a user's program does with an installed Lens: make an engine without a window, build a small scene, and draw it.
#include <lens/lens.hpp>

#include <cstdio>
#include <string>
#include <vector>

int main()
{
    Lens::EngineConfig config;
    config.headless = true;
    config.device.backend = Lens::Backend::Null; // the check is about the package, not about a GPU
    auto engine = Lens::Engine::create(config);
    if (!engine) {
        std::fprintf(stderr, "no engine: %s\n", Lens::lastError());
        return 1;
    }
    Lens::Scene& scene = engine->scene();
    scene.create("Camera").setCamera();
    scene.setActiveCamera(scene.find("Camera"));
    scene.create("Cube").setMesh(engine->assets().cube());
    if (!engine->beginFrame()) return 2;
    std::vector<uint8_t> pixels(16 * 16 * 4);
    if (!engine->renderToImage({16, 16}, pixels.data(), pixels.size())) return 3;
    engine->endFrame();
    std::printf("consumer ok: Lens %s, %zu entities, %llu frame\n", Lens::version(), scene.entityCount(),
                static_cast<unsigned long long>(engine->frameCount()));
    return 0;
}
