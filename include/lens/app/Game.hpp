#pragma once

#include <cstddef>
#include <lens/Api.hpp>
#include <lens/app/Engine.hpp>

namespace Lens {

    // What a game knows about itself when it starts.
    struct GameInfo {
        const char* title;            // the window title (the project file's "title")
        const char* projectDirectory; // the folder of the project file; "" if the game has none. Paths of the game's own files are relative to it.
    };

    // The part of a game that belongs to no entity: the rules, the score, the level that is built at the start, the keys of the game itself. Entities
    // (see Entity) are the things in the world; the Game is what ties them together. A game has at most one, and the engine makes it, so it needs no `main`:
    //
    //     class MyGame final : public Lens::Game {
    //     public:
    //         void onStart(Lens::Engine& engine, const Lens::GameInfo&) override { engine_ = &engine; engine.scene().spawn<Player>("Player"); }
    //         void onUpdate(double deltaTime) override { ...check the rules... }
    //     private:
    //         Lens::Engine* engine_{nullptr};
    //     };
    //     LENS_GAME(MyGame);
    //
    // The hooks run in this order: onOption (for the command-line options of the game), onConfigure, then the engine is made and the startup scene
    // loaded, onStart, onUpdate every frame (after every entity has run), onShutdown, and the object is released. Hooks must not let exceptions out.
    //
    // The object is made by your program (`new` in your module) and freed by your program (through release()), never by the library's allocator.
    class Game {
    public:
        virtual ~Game() = default;

        // The engine met an argument it does not know. `arguments[0]` is that argument, followed by the rest of the command line. Return how many of
        // them are yours (an option and its value: 2), or 0 if it is not an option of this game, which is an error the engine reports. Optional.
        virtual size_t onOption(const char* const* arguments, size_t count)
        {
            static_cast<void>(arguments);
            static_cast<void>(count);
            return 0;
        }
        // The options of the game, one per line, for --help ("  --seed N   the level to play"). Optional.
        [[nodiscard]] virtual const char* usage() const { return ""; }

        // The configuration the engine is about to be made with (the project's, the command line's), for the game to adjust: the settings file, the
        // developer tools, anything. Strings you put in it must outlive the engine (members of this object do).
        virtual void onConfigure(EngineConfig& config) { static_cast<void>(config); }

        // The engine exists and the startup scene is loaded. Build the world here.
        virtual void onStart(Engine& engine, const GameInfo& info)
        {
            static_cast<void>(engine);
            static_cast<void>(info);
        }
        // Every frame, after every entity has run and before the frame is drawn.
        virtual void onUpdate(double deltaTime) { static_cast<void>(deltaTime); }
        // The frame loop is over (the window was closed, or --frames was reached); the engine still exists.
        virtual void onShutdown() {}

        // The engine calls this to delete the object. It is defined here, in the header, so it runs inside the module that created the object.
        virtual void release() { delete this; }
    };

    using GameFactory = Game* (*)();

    // Makes the game's type known to the engine. LENS_GAME calls this before main() starts. A second registration replaces the first.
    LENS_API bool registerGameType(const char* name, GameFactory factory);

    namespace detail {

        struct GameRegistrar {
            GameRegistrar(const char* name, GameFactory factory) { registerGameType(name, factory); }
        };

    } // namespace detail

} // Lens

// Makes `Type` (derived from Lens::Game, with a default constructor) the game of this program: write it once, in a .cpp file that is part of the
// executable itself (see lens_add_game), not of a static library, which the linker would drop for being unreferenced.
#define LENS_GAME(Type)                                                                                                          \
    static const ::Lens::detail::GameRegistrar LENS_ENTITY_NAME_(lensGameRegistrar_, __COUNTER__){#Type, []() -> ::Lens::Game* { return new Type(); }}
