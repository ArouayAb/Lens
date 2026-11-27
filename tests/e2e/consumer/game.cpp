// A game as someone who installed Lens writes it: an Entity type, a Game, and no main().
#include <lens/lens.hpp>

#include <cstdio>

namespace {

    int updates = 0;

    class Ticker final : public Lens::Entity {
    public:
        void onUpdate() override { ++updates; }
    };
    LENS_ENTITY(Ticker);

    class ConsumerGame final : public Lens::Game {
    public:
        void onStart(Lens::Engine& engine, const Lens::GameInfo& info) override
        {
            engine.scene().spawn<Ticker>("Ticker");
            std::printf("consumer game started: %s, %zu entities\n", info.title, engine.scene().entityCount());
        }
        void onShutdown() override { std::printf("consumer game ok: %d updates\n", updates); }
    };
    LENS_GAME(ConsumerGame);

} // namespace
