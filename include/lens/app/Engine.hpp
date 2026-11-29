#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Api.hpp>
#include <lens/assets/Assets.hpp>
#include <lens/input/Actions.hpp>
#include <lens/audio/Audio.hpp>
#include <lens/canvas/Canvas.hpp>
#include <lens/scene/Physics.hpp>
#include <lens/profiling/Profiler.hpp>
#include <lens/scene/DebugDraw.hpp>
#include <lens/Error.hpp>
#include <lens/input/Input.hpp>
#include <lens/Ptr.hpp>
#include <lens/scene/Scene.hpp>
#include <lens/scene/Entity.hpp>
#include <lens/app/Settings.hpp>
#include <lens/profiling/Stats.hpp>
#include <lens/app/Window.hpp>
#include <lens/core/Rect.hpp>

namespace Lens {

    // Which graphics API draws. Auto picks the best one that is available.
    enum class Backend {
        Auto,
        Vulkan,
        Null, // draws nothing; for tests and tools that only need the scene
    };

    // The window of the engine. Ignored when the engine is headless.
    struct WindowConfig {
        const char* title = "Lens";
        bool resizable = true;
    };

    // The graphics device, chosen once when the engine is created (it cannot change later, unlike the settings).
    struct DeviceConfig {
        Backend backend = Backend::Auto;
        bool validation = true; // extra error checking in debug builds of the graphics API
    };

    // How the engine measures time. A fixed time makes every run produce the same picture, for tests and screenshots.
    struct ClockConfig {
        bool fixed = false;     // make time() constant
        double fixedTime = 0.0; // what time() is, in seconds, when `fixed`
        // A frame that took long calls Entity::onFixedUpdate (and steps the physics) several times, at most this many (a game that falls behind slows down instead of
        // falling further behind). How long a step is, is a setting: settings().physics.stepsPerSecond.
        int maxFixedSteps = 8;
    };

    // Where sound goes. Auto opens the sound device, except in a headless engine (nothing to look at, nothing to hear: tests, servers, tools), which gets none. Device
    // asks for one in any case, and None for none. Without a device voices still start, take their time and end; and a machine where none can be opened is the same.
    enum class AudioOutput { Auto, Device, None };

    struct AudioConfig {
        AudioOutput output = AudioOutput::Auto;
    };

    // How to create the engine, one group per concern. Every field has a sensible default, so `Engine::create({})` works.
    // The inspection server: a socket that a tool can use to look at this engine, pause it, step it by an exact number of frames and read its state. For development and tests; nothing is listening unless
    // `socket` is set. Release builds are made without it (the library is built with LENS_INSPECT off): there the setting is ignored, with a note on std::clog.
    struct InspectConfig {
        // The file of a Unix socket to listen on, for example "/tmp/lens.sock" (null or "" for none). It is private to the user, and removed when the engine ends.
        const char* socket = nullptr;
        // The engine builds its world, then waits, held at frame 0, until a client lets it run or steps it (so a tool can start from the first frame).
        bool waitAtStart = false;
        // The folder of golden pictures (assert.image compares the scene with them, assert.record writes them): null or "" for a folder named "goldens" in the working directory. The inspection tool names a golden, never a path.
        const char* goldenDirectory = nullptr;
        // The folder that scene.load and scene.save read and write scene files in: null or "" for a folder named "scenes" in the working directory. A tool names a file inside it, never a path outside.
        const char* sceneDirectory = nullptr;
    };

    struct EngineConfig {
        // No window at all: render with renderToImage(). Useful for servers, tests and screenshots.
        bool headless = false;
        WindowConfig window;
        DeviceConfig device;
        ClockConfig clock;
        AudioConfig audio;

        // How the engine starts: window size and mode, vsync, texture filtering, developer tools. The engine limits what the
        // machine cannot do (see Engine::capabilities). Settings can be changed later with Engine::applySettings.
        EngineSettings settings;

        // A file for the player's settings (null or "" for none). If it exists when the engine is created it is read on top of `settings` (a file
        // that cannot be read is ignored, with a note on std::clog); Engine::saveSettings() and Engine::loadSettings() use it. The game chooses where
        // it is (usually in the user's settings folder); a game run by Lens::runApplication gets one from its project file.
        const char* settingsFile = nullptr;

        // The inspection server (off by default; see InspectConfig).
        InspectConfig inspect;
    };

    // One line of the list of a game's controls, for the developer tools to show: the keys (any text: "W A S D", "Space", "F5")
    // and what they do ("move", "jump", "save settings").
    struct ControlHint {
        const char* keys;
        const char* description;
    };

    // The entry point of Lens: a window, a graphics device, a scene and the assets, and the frame loop.
    //
    //     auto engine = Lens::Engine::create({.window = {.title = "My game"}});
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
        // What the player can do, by name, and which keys and buttons do it (see Actions). Their bindings are saved in the settings file.
        [[nodiscard]] virtual Actions& actions() = 0;
        // Rays, overlap tests and moving a character through the colliders of the scene (see Physics).
        [[nodiscard]] virtual Physics& physics() = 0;
        // Playing sounds (see Audio and Assets::loadSound).
        [[nodiscard]] virtual Audio& audio() = 0;
        [[nodiscard]] virtual Window* window() = 0; // null in a headless engine

        // --- The frame loop -----------------------------------------------------------------------------------
        // beginFrame: handles window events, advances the time, runs the entities' hooks. Returns false when the program
        // should stop (the window was closed or requestQuit() was called). endFrame: draws the scene and shows it.
        [[nodiscard]] virtual bool beginFrame() = 0;
        virtual void endFrame() = 0;
        virtual void requestQuit() = 0;

        [[nodiscard]] virtual double time() const = 0;      // seconds since the engine started
        [[nodiscard]] virtual double deltaTime() const = 0; // seconds the last frame took
        [[nodiscard]] virtual uint64_t frameCount() const = 0;

        // Runs frames until the window closes. `update` is called once per frame after the entities, before drawing:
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

        // --- Entity types by name ------------------------------------------------------------------------------
        // Makes an Entity type usable from scene files and Scene::spawnType in this engine only. Most games use LENS_ENTITY instead, which
        // registers a type for every engine without any call.
        virtual bool registerEntity(const char* name, EntityFactory factory, void* userData) = 0;

        // For a type with a default constructor, or one taking `const Properties&`: engine.registerEntity<Climber>("Climber").
        template<typename T>
        bool registerEntity(const char* name)
        {
            return registerEntity(name, &detail::makeEntity<T>, nullptr);
        }

        // --- Settings and statistics --------------------------------------------------------------------------
        // The settings in force. A change is made with applySettings, which limits it to what the machine supports and
        // returns whether it had to adjust something; settings() then shows what is really in force.
        [[nodiscard]] virtual const EngineSettings& settings() const = 0;
        [[nodiscard]] virtual const Capabilities& capabilities() const = 0;
        virtual ApplyResult applySettings(const EngineSettings& settings) = 0;

        // The settings file (EngineConfig::settingsFile), or "" if there is none.
        [[nodiscard]] virtual const char* settingsFile() const = 0;
        // Writes the settings in force to the settings file. Returns false, and sets Lens::lastError(), if there is no file or it cannot be written.
        virtual bool saveSettings() = 0;
        // Reads the settings file and applies it (see applySettings). `applied` is false, and Lens::lastError() says why, if there is no file or it
        // cannot be read.
        virtual ApplyResult loadSettings() = 0;

        // Numbers about the last frame and about memory. The reference stays valid, and is updated, until the engine is released.
        [[nodiscard]] virtual const EngineStats& stats() const = 0;

        // Scoped timers: where the CPU time of the last frame went, by part, and a way to time your own code (see Profiler). Records only while
        // settings().developer.profiler is true.
        [[nodiscard]] virtual Profiler& profiler() = 0;

        // Lines and shapes drawn for one frame, for seeing what the game is doing (see DebugDraw). Does nothing unless the developer
        // tools are enabled.
        [[nodiscard]] virtual DebugDraw& debug() = 0;

        // Text and rectangles drawn on top of the game for one frame: scores, bars, messages (see Canvas).
        [[nodiscard]] virtual Canvas& canvas() = 0;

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

        // --- Light probes ---------------------------------------------------------------------------------------
        // Fills the probes of every LightProbeVolume of the scene (see LightProbeVolume) by looking at the scene from each probe in six directions: the scene's lights, shadows, fog and sky are seen, and what is
        // seen is kept as the light that surfaces will get there. Call it when the scene is built, and again when a light or a wall that matters has moved (the probes do not follow: they are a picture
        // taken once). `bounces` from 1 to 3: with 2 or more the second picture is lit by what the first one found, so a red wall's light reaches the floor and what the floor then lights. It takes about a second
        // for a hundred probes. Returns the number of probes baked, 0 when there is no volume (and lastError() says why when a volume cannot be baked: a size of 0, fewer than two probes on an axis, more than
        // maxLightProbes). Must be called from the engine's thread, never inside a frame.
        virtual size_t bakeLightProbes(int bounces) = 0;
        size_t bakeLightProbes() { return bakeLightProbes(1); }
        // Forgets what was baked: the scene is lit as it was without probes.
        virtual void clearLightProbes() = 0;
        // How many probes are baked now, in all the volumes.
        [[nodiscard]] virtual size_t lightProbeCount() const = 0;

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
