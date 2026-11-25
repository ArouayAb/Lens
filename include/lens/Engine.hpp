#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Api.hpp>
#include <lens/Assets.hpp>
#include <lens/DebugDraw.hpp>
#include <lens/Error.hpp>
#include <lens/Input.hpp>
#include <lens/Ptr.hpp>
#include <lens/Scene.hpp>
#include <lens/Script.hpp>
#include <lens/Settings.hpp>
#include <lens/Stats.hpp>
#include <lens/Window.hpp>
#include <lens/core/Rect.hpp>

namespace Lens {

    // Which graphics API draws. Auto picks the best one that is available.
    enum class Backend {
        Auto,
        Vulkan,
        Null, // draws nothing; for tests and tools that only need the scene
    };

    // How to create the engine. Every field has a sensible default, so `Engine::create({})` works.
    struct EngineConfig {
        const char* title = "Lens";
        bool resizable = true;
        bool showFrameRate = false; // append the frame time and FPS to the window title once per second
        // No window at all: render with renderToImage(). Useful for servers, tests and screenshots.
        bool headless = false;
        Backend backend = Backend::Auto;
        bool validation = true; // extra error checking in debug builds of the graphics API

        // How the engine starts: window size and mode, vsync, texture filtering, developer tools. The engine limits what the
        // machine cannot do (see Engine::capabilities). Settings can be changed later with Engine::applySettings.
        EngineSettings settings;

        // Make time() constant, so every run produces the same picture (for tests and screenshots).
        bool useFixedTime = false;
        double fixedTime = 0.0;
    };

    // One line of the list of a game's controls, for the developer tools to show: the keys (any text: "W A S D", "Space", "F5")
    // and what they do ("move", "jump", "save settings").
    struct ControlHint {
        const char* keys;
        const char* description;
    };

    // The entry point of Lens: a window, a graphics device, a scene and the assets, and the frame loop.
    //
    //     auto engine = Lens::Engine::create({.title = "My game"});
    //     engine->scene().create("Cube").setMesh(engine->assets().cube());
    //     engine->run();
    //
    // The engine belongs to you but is destroyed by the library that created it: use Lens::Ptr (what create() returns),
    // or call release().
    class Engine {
    public:
        // Destroys the engine and everything it owns. Everything you got from it becomes invalid.
        virtual void release() = 0;

        [[nodiscard]] virtual Scene& scene() = 0;
        [[nodiscard]] virtual Assets& assets() = 0;
        [[nodiscard]] virtual Input& input() = 0;
        [[nodiscard]] virtual InputSink& inputSink() = 0;
        [[nodiscard]] virtual Window* window() = 0; // null in a headless engine

        // --- The frame loop -----------------------------------------------------------------------------------
        // beginFrame: handles window events, advances the time, runs the scripts. Returns false when the program
        // should stop (the window was closed or requestQuit() was called). endFrame: draws the scene and shows it.
        [[nodiscard]] virtual bool beginFrame() = 0;
        virtual void endFrame() = 0;
        virtual void requestQuit() = 0;

        [[nodiscard]] virtual double time() const = 0;      // seconds since the engine started
        [[nodiscard]] virtual double deltaTime() const = 0; // seconds the last frame took
        [[nodiscard]] virtual uint64_t frameCount() const = 0;

        // Runs frames until the window closes. `update` is called once per frame after the scripts, before drawing:
        // engine.run([](Lens::Engine& engine, double dt) { ... });
        template<typename F>
        void run(F&& update)
        {
            while (beginFrame()) {
                update(*this, deltaTime());
                endFrame();
            }
        }
        void run()
        {
            run([](Engine&, double) {});
        }

        // --- Scripts by name ----------------------------------------------------------------------------------
        // Makes a script usable from scene files and Scene::addScript(entity, "Name").
        virtual bool registerScript(const char* name, ScriptFactory factory, void* userData) = 0;

        // For a script with a constructor taking `const ScriptParams&`: engine.registerScript<Climber>("Climber").
        template<typename T>
        bool registerScript(const char* name)
        {
            return registerScript(name, [](const ScriptParams& params, void*) -> Script* { return new T(params); }, nullptr);
        }

        // --- Settings and statistics --------------------------------------------------------------------------
        // The settings in force. A change is made with applySettings, which limits it to what the machine supports and
        // returns whether it had to adjust something; settings() then shows what is really in force.
        [[nodiscard]] virtual const EngineSettings& settings() const = 0;
        [[nodiscard]] virtual const Capabilities& capabilities() const = 0;
        virtual ApplyResult applySettings(const EngineSettings& settings) = 0;

        // Numbers about the last frame and about memory. The reference stays valid, and is updated, until the engine is released.
        [[nodiscard]] virtual const EngineStats& stats() const = 0;

        // Lines and shapes drawn for one frame, for seeing what the game is doing (see DebugDraw). Does nothing unless the developer
        // tools are enabled.
        [[nodiscard]] virtual DebugDraw& debug() = 0;

        // --- Controls shown by the developer tools ----------------------------------------------------------------
        // Tells the engine what the game's controls are. While the developer tools are enabled (settings().developer.enabled) the engine
        // adds them to the end of the window's title and lists them in the overlay, next to its own (the overlay key). The text is
        // copied. Calling it again replaces the list. Planned: real key bindings that are settings the player can change (step 12.3);
        // the hints will then come from the bindings.
        virtual void setControlHints(const ControlHint* hints, size_t count) = 0;

        template<size_t N>
        void setControlHints(const ControlHint (&hints)[N])
        {
            setControlHints(hints, N);
        }

        // --- Information --------------------------------------------------------------------------------------
        [[nodiscard]] virtual Backend backend() const = 0;   // the backend that was actually chosen
        [[nodiscard]] virtual const char* gpuName() const = 0;

        // --- Offscreen rendering ------------------------------------------------------------------------------
        // Draws the current scene into an image of the given size, without showing it. Writes width * height * 4 bytes
        // (red, green, blue, alpha; sRGB encoded, like a screenshot) to `rgba`. Returns false if `capacity` is too small or
        // something failed (see Lens::lastError()).
        virtual bool renderToImage(SizeI size, uint8_t* rgba, size_t capacity) = 0;
        // The same, saved as a PNG file.
        virtual bool renderToFile(SizeI size, const char* pngPath) = 0;

        std::vector<uint8_t> renderToImage(SizeI size)
        {
            std::vector<uint8_t> pixels(static_cast<size_t>(size.width) * static_cast<size_t>(size.height) * 4);
            if (!renderToImage(size, pixels.data(), pixels.size())) pixels.clear();
            return pixels;
        }

        // --- Creating an engine -------------------------------------------------------------------------------
        // Throws Lens::Error if the engine cannot be created (no window, no usable graphics device, ...).
        [[nodiscard]] static inline Ptr<Engine> create(const EngineConfig& config = {});

    protected:
        ~Engine() = default; // destroyed through release()
    };

    // The function behind Engine::create. Returns nullptr on failure; Lens::lastError() says why.
    LENS_API Engine* createEngine(const EngineConfig& config);

    inline Ptr<Engine> Engine::create(const EngineConfig& config)
    {
        Engine* engine = createEngine(config);
        if (engine == nullptr) {
            throw Error(lastError());
        }
        return Ptr<Engine>(engine);
    }

} // Lens
