#pragma once

#include <cstdint>
#include <lens/Api.hpp>
#include <lens/input/Input.hpp>
#include <lens/app/Window.hpp>
#include <lens/core/Rect.hpp>

// Settings are what a player may change while playing, and that a game wants to show in an options menu, save and
// restore: how the picture is paced, the window mode, the quality of texture filtering, developer tools.
// The engine provides the mechanism (applying a change, limiting it to what the machine supports, saving and loading);
// the game decides when and how: which keys or menu items, and where the file lives.
//
//     EngineSettings settings = engine->settings();
//     settings.graphics.vsync = nextVsyncMode(engine->capabilities(), settings.graphics.vsync);
//     engine->applySettings(settings);
//     saveSettings(engine->settings(), "settings.json");

namespace Lens {

    // How the window is paced. Off shows frames as soon as they are drawn (fastest, may tear). On waits for the display
    // (classic vsync). LowLatency also syncs to the display but always shows the newest finished frame. A machine may
    // not offer all of them: see Capabilities.
    enum class VsyncMode { Off, On, LowLatency };

    // How the HDR picture (light of any brightness) is turned into what a screen shows. Aces is the filmic default: contrast, and a soft shoulder
    // that keeps bright things bright without clipping them. Reinhard is simpler and flatter. Neutral (Khronos PBR Neutral) keeps colours as they
    // are, and only compresses the brightest part. Linear cuts everything at 1, which is what happens without tone mapping (to compare).
    enum class ToneMapper { Aces, Reinhard, Neutral, Linear };

    // How good the shadows of the sun are: the size of its shadow map (more pixels, sharper edges, more memory and time). Off draws no shadows at all.
    enum class ShadowQuality { Off, Low, Medium, High };

    inline constexpr float minimumExposure = -8.0f; // in stops
    inline constexpr float maximumExposure = 8.0f;

    struct GraphicsSettings {
        VsyncMode vsync = VsyncMode::On;
        WindowMode windowMode = WindowMode::Windowed;
        SizeI windowSize{1280, 720}; // the size of the window when it is windowed
        // A ceiling for anisotropic filtering of every texture (see TextureOptions). 1 turns it off; the graphics card
        // limits the value (usually 16).
        float anisotropy = 16.0f;
        // Anti-aliasing: samples taken inside every pixel, which smooths jagged edges. 1 = off; 2, 4 or 8, as far as the graphics card
        // supports (see Capabilities). Costs memory and speed in proportion.
        int msaa = 1;
        // How bright the picture is, in stops (a stop is a factor of two: +1 doubles the light, -1 halves it), from -8 to 8. The scene is drawn in
        // HDR, and this decides which part of it the tone mapper brings into the visible range.
        float exposure = 0.0f;
        ToneMapper toneMapper = ToneMapper::Aces;
        // Whether the scene is drawn in HDR (16-bit floating point: light brighter than 1 is kept, and the exposure and the tone mapper decide what
        // shows). Off, the scene is drawn into an ordinary 8-bit image, like before HDR existed: light above 1 is cut off, the exposure and the tone
        // mapper have no effect, and the picture takes half the memory.
        bool hdr = true;
        // Shadows of the directional light (the sun) on everything the scene draws: Off, or a shadow map of 1024 (Low), 2048 (Medium) or 4096 (High) pixels across, shared by the cascades (below)
        // pixels. Costs another pass over the scene and the memory of the map.
        ShadowQuality shadows = ShadowQuality::Medium;
        // Bloom: light that is brighter than white glows, as it does in a camera and in the eye: a lamp, the sun on a shiny surface, a very bright sky get a soft halo. Needs `hdr` (without it nothing
        // is brighter than white). Off by default; the glow is made at half the size and costs a few small passes.
        bool bloom = false;
        // How much of the glow is added to the picture, from 0 to 2: 0.2 is a hint of it, 1 is the glow as bright as the light it comes from.
        float bloomIntensity = 0.2f;
        // Ambient occlusion: the ambient light (the sky's, and the plain ambient colour) is dimmer in creases and corners and under things, where less of the sky can reach: where a wall meets the floor,
        // under a crate. Done in screen space from the depth of the picture, so it costs a pass of drawing the opaque things again, and two full-screen passes. Off by default.
        bool ssao = false;
        // How far from a point, in metres, things can hide it: bigger shows wider dark patches. From 0.05 to 5.
        float ssaoRadius = 0.5f;
        // How dark the occlusion is: 1 as it is measured, more is darker, less is a hint. From 0 to 4.
        float ssaoIntensity = 1.0f;
        // Reflections in screen space: a metal or a smooth surface shows what the picture itself has in the direction of the mirror (a wall in a polished floor, a cube in a shiny one). It can only
        // show what is on the screen: what is off the edge, behind the thing, or behind the camera is not there, and fades out. The sky and the environment are reflected by the lighting already. Needs
        // the same depth pass as `ssao`. Off by default.
        bool ssr = false;
        // How far a reflection ray goes, in metres, from 1 to 200: further finds more and is coarser.
        float ssrDistance = 20.0f;
        // How strong the reflections are, from 0 to 2.
        float ssrIntensity = 1.0f;
        // Depth of field: what is at the focus distance is sharp, and what is nearer or farther is blurred, as through a camera's lens: a way to say where to look. A model of a lens (the blur grows with how far
        // from the focus a thing is, as a share of its own distance), not an exact one. It needs the same depth pass as `ssao`. Glass and cut-outs are not in that depth, so they are blurred as what is
        // behind them. The glow and the reflections are added after the blur (they are not blurred). Off by default.
        bool dof = false;
        // The distance in front of the camera, in metres, that is in focus: from 0.1 to 1000.
        float dofFocusDistance = 10.0f;
        // The opening of the lens as an f-number, from 1 to 22: a small one (1.4) blurs a lot, a large one (16) hardly at all.
        float dofAperture = 2.8f;
        // The most a thing can be blurred, in pixels (of the picture, at any size), from 1 to 32.
        float dofMaxBlur = 12.0f;
        // Temporal anti-aliasing: every frame the picture is drawn shifted by a fraction of a pixel, and the frames are blended, so edges and thin things are smooth (and the grain of the ambient occlusion
        // and the reflections settles). It works with `msaa` (use both for the cleanest edges) and needs the depth pass of `ssao`, which then also writes the velocity of everything that is drawn, so things that move
        // are followed. Glass is blended in the picture, which has no velocity for it, and particles are drawn over the result, after the blend. Off by default.
        bool taa = false;
        // How much of the earlier frames stays in the picture, from 0.5 (quick to follow, less smooth) to 0.98 (smoother, more trail). 0.9 is a good start.
        float taaHistory = 0.9f;
        // Global illumination in screen space: light that bounces off what is on the screen onto other things on the screen, one bounce (a red wall tints the floor next to it, a bright lamp lights the
        // corner behind it). Rays from every pixel look for what is near it in the depth image, and take the light they find from the picture of the last frame, which is filtered over frames: it needs the
        // frames to settle, and it only knows what is on the screen (what is behind the camera or out of view bounces nothing). It adds to the diffuse light of what is drawn, so shiny metals take none; where its rays meet something near, the light of the baked light probes (if there are any) gives way to it.
        // It needs the depth pass (and its velocity), like temporal anti-aliasing, which it works best with. Off by default.
        bool ssgi = false;
        // How far, in metres, a ray looks for light: from 0.5 to 10. Near things tint each other strongly; a long ray finds more, and is coarser.
        float ssgiRadius = 2.0f;
        // How much of the found light is added, from 0 to 4: 1 is the light as found.
        float ssgiIntensity = 1.0f;
        // Motion blur: when the camera moves or turns the picture is smeared along the movement, the near things more than the far (as a camera with its shutter open), and so are things that move by themselves. Glass and particles
        // are not in the velocity image and take the blur of what is behind them. It needs the same depth pass as `ssao`, which then also writes the velocity, and comes after the depth of field. Off by default.
        bool motionBlur = false;
        // How much of each frame's movement is blurred, from 0.05 to 1: 0.5 is a shutter open for half the frame (the look of film), 1 the whole frame.
        float motionBlurStrength = 0.5f;
        // The look of the picture, after the tone curve. The neutral values (1, 1, 0, 0) do nothing at all: the picture is exactly the one without them.
        // Contrast around the middle grey: above 1 pushes light and dark apart, below 1 flattens. From 0.5 to 2.
        float contrast = 1.0f;
        // Saturation: 0 is black and white, 1 as it is, 2 twice as vivid. From 0 to 2.
        float saturation = 1.0f;
        // Warmth: from -1 (cool, blue) to 1 (warm, orange).
        float warmth = 0.0f;
        // Vignette: how dark the corners of the picture get, from 0 (none) to 1 (black), and how far from the middle it starts (0 the middle, 1 the corners; 0.5 by default).
        float vignette = 0.0f;
        float vignetteRadius = 0.5f;
        // The sun's shadow is cut into cascades: slices of what the camera sees, by distance, each with a part of the shadow map of its own, so the near ones (which are small) get many pixels for
        // each metre and the far ones fewer. 1 to 4: more are sharper near the camera and cost more draws. With one the whole range shares the map.
        int shadowCascades = 3;
        // How many of the biggest mip levels of a texture that is loaded from now on are left out: 0 keeps the picture at its size, 1 uses half the width and height (a quarter of the memory), 2 a quarter
        // (a sixteenth), 3 an eighth. A way to make a world fit a smaller graphics card; textures that were loaded before the change keep their size. 0 to 3. Pictures made by the game with
        // `createTexture` are never reduced.
        int textureMipSkip = 0;
        // Level of detail: a mesh that has coarser versions (see MeshLod; models get them from `lens_meshlod`) is drawn with the coarsest one whose difference from the full mesh covers no more than this
        // many pixels of the picture, so far things use far fewer triangles. 0 switches it off (every mesh is drawn in full); more is faster and shows the change sooner. From 0 to 16.
        float lodPixelError = 1.0f;
        // How far in front of the camera the sun's shadows reach, in metres (no further than the camera's far plane). Beyond it everything is lit.
        float shadowDistance = 100.0f;
        // How soft the edges of the sun's shadows are: the size the sun has in the sky, in degrees (the real one is 0.53). A shadow is sharp where the thing that casts it touches what it falls on, and softer the
        // further apart they are (the shadow of a tree is sharp at its foot and blurred at its top). 0 is the sharpest the shadow map can give (the edge is only smoothed over a pixel or two). From 0 to 10.
        float shadowSoftness = 1.0f;
        // Whether a scene's environment (its sky, see Scene::setEnvironment) is used: it lights, it is reflected and it is the background. Off, the scene
        // is lit by its ambient colour only, with a flat background, as if it had no environment. For comparing, and for machines that are short of time.
        bool environment = true;
        // Whether what the camera cannot see is left out of the drawing: an object whose box is entirely outside the view is not given to the GPU at all. It changes nothing about the picture (there
        // is a test that it does not) and saves a draw call for everything outside; off, everything is drawn and the GPU leaves out what is outside itself, which costs the draw calls. For comparing.
        bool culling = true;
        // Whether objects that are drawn the same way (the same mesh and the same material) are drawn together, in one call to the GPU with one instance for each: a thousand crates are one draw
        // call and not a thousand. The picture is the same (a test compares them); off, every object is a draw call of its own, which is what the GPU's driver pays for. For comparing.
        bool instancing = true;
        // Whether each part of the picture only looks at the point lights that can reach it (the picture is cut in 16 by 9 tiles, each with its own list of at most 32 lights, the nearest
        // to the camera first). The picture is the same when no more than 32 lights share a tile (a test compares them); off, every tile lists the 32 nearest lights, which is what every
        // pixel then checks. For comparing.
        bool lightCulling = true;
    };

    inline constexpr int minimumHistoryFrames = 60;
    inline constexpr int maximumHistoryFrames = 36000;
    inline constexpr float maximumHitchMs = 10000.0f;

    // Developer tools. One master switch turns the visible ones on: the overlay, and the list of the game's controls
    // in the window's title bar and in the overlay. Everything about them (showing the controls, the overlay and its key)
    // works only while `enabled` is true, so a released game carries no trace of them.
    struct DeveloperSettings {
        bool enabled = false;
        bool profiler = false;    // record scoped timers and the history of frames (see Engine::profiler): where the CPU time of a frame went, by part, and which frames were slow. Works without `enabled`
        bool collectStats = true; // measure frame times, memory and so on (see Engine::stats); cheap, but not free. Works without `enabled`
        // How many of the last frames the profiler remembers (see Profiler::historyAt), from 60 to 36000. Costs a few dozen bytes a frame.
        int historyFrames = 600;
        // What the profiler calls a hitch: a frame that took longer than this many milliseconds (see Profiler::hitchAt). 0 lets it decide from what the recent
        // frames took: twice their median, and at least 8 ms.
        float hitchMs = 0.0f;
        // The overlay is a panel the engine draws over the game with frame times, a graph, memory and counters, and the
        // controls. It is shown while `enabled` and `overlay` are both true.
        bool overlay = true;
        // Whether what a game draws with Engine::debug() is shown while `enabled` is true.
        bool debugDraw = true;
        // Whether the window title shows the frame time and the frame rate, updated once per second. Works without `enabled`, like
        // `collectStats`; a window that is not there has no title to show it in.
        bool frameRateInTitle = false;
        // A key that shows and hides the overlay while `enabled` is true. The engine reads it for this one purpose; a game that
        // wants the key for itself sets Key::Count here and changes `overlay` from its own code.
        Key overlayKey = Key::F3;
        // A key that shows the next page of the overlay (frame, scopes, GPU and passes, physics) while the overlay is shown. Key::Count for none.
        Key overlayPageKey = Key::F4;
        // The size of the overlay's text relative to its default (1 = 12 points: 12 pixels on an ordinary screen, 24 on a
        // Retina screen). It does not depend on the size of the window or its mode, so the text looks the same everywhere.
        float overlayScale = 1.0f;
    };

    // How the player's hands are read: the mouse and the gamepad. (Which key does what is Actions, which has its own place in the settings file.)
    inline constexpr float minimumMouseSensitivity = 0.05f;
    inline constexpr float maximumMouseSensitivity = 20.0f;
    inline constexpr float maximumGamepadDeadZone = 0.9f;

    struct InputSettings {
        // How much the mouse moves what is bound to it (an action with Lens::MouseAxis::MoveX or MoveY): the movement in pixels is multiplied by this. 1 is
        // as it comes; from 0.05 to 20.
        float mouseSensitivity = 1.0f;
        // Whether moving the mouse up gives a negative number for MoveY (up on the screen is smaller y) or a positive one: for the players who push the
        // mouse forward to look down.
        bool invertY = false;
        // How far a stick or a trigger has to be moved before it counts, as a share of its whole way, from 0 to 0.9. Takes away the drift of a stick
        // that does not rest quite at the middle; the rest of the way is stretched to still reach 1 (see Input::axis).
        float gamepadDeadZone = 0.15f;
    };

    // How the physics is paced. It runs in steps of a fixed length whatever the framerate is (see Entity::onFixedUpdate), as many of them in a frame as the time that
    // passed asks for, so a body falls the same way at 30 and at 300 frames a second; the pictures between steps are blended, so it also looks smooth.
    inline constexpr float maximumBloomIntensity = 2.0f;
    inline constexpr float minimumContrast = 0.5f;
    inline constexpr float maximumContrast = 2.0f;
    inline constexpr float maximumSaturation = 2.0f;
    inline constexpr float minimumSsgiRadius = 0.5f;
    inline constexpr float maximumSsgiRadius = 10.0f;
    inline constexpr float maximumSsgiIntensity = 4.0f;
    inline constexpr float minimumMotionBlurStrength = 0.05f;
    inline constexpr float maximumMotionBlurStrength = 1.0f;
    inline constexpr float minimumTaaHistory = 0.5f;
    inline constexpr float maximumTaaHistory = 0.98f;
    inline constexpr float minimumDofFocus = 0.1f;
    inline constexpr float maximumDofFocus = 1000.0f;
    inline constexpr float minimumDofAperture = 1.0f;
    inline constexpr float maximumDofAperture = 22.0f;
    inline constexpr float maximumDofBlur = 32.0f;
    inline constexpr float minimumSsrDistance = 1.0f;
    inline constexpr float maximumSsrDistance = 200.0f;
    inline constexpr float maximumSsrIntensity = 2.0f;
    inline constexpr float minimumSsaoRadius = 0.05f;
    inline constexpr float maximumSsaoRadius = 5.0f;
    inline constexpr float maximumSsaoIntensity = 4.0f;
    inline constexpr int maximumShadowCascades = 4;
    inline constexpr int maximumTextureMipSkip = 3;
    inline constexpr float maximumLodPixelError = 16.0f;
    inline constexpr float maximumShadowSoftness = 10.0f;
    inline constexpr float minimumShadowDistance = 1.0f;
    inline constexpr float maximumShadowDistance = 5000.0f;
    inline constexpr int minimumStepsPerSecond = 10;
    inline constexpr int maximumStepsPerSecond = 480;
    inline constexpr int minimumBodyLimit = 16;
    inline constexpr int maximumBodyLimit = 50000;
    inline constexpr float maximumTimeScale = 10.0f;

    struct PhysicsSettings {
        // The physics rate, from 10 to 480: more steps are steadier (stacks, fast things) and cost more time; 60 is usual, a game with fast shooting wants 120 or more.
        int stepsPerSecond = 60;
        // How fast the physics (and the fixed updates) run compared with real time: 1 as it is, 0.25 slow motion, 0 paused, 2 twice as fast. From 0 to 10. The entities'
        // onUpdate and the clock are not affected.
        float timeScale = 1.0f;
        // How many rigid bodies the simulation can hold, from 16 to 50,000 (the memory it works in grows with it, 4 KB a body). An entity with a RigidBody beyond this gets no body, and a warning
        // says so. Changing it while the game runs makes the simulation again: the bodies are made again where they are, and their speeds are lost.
        int maxBodies = 4096;
    };

    // How loud things are, from 0 (silent) to 1 (as loud as the sounds are made). A voice is on the Music or the Effects bus (see AudioBus); what is heard is its
    // own volume times its bus's times the master. For the sliders of an options menu.
    struct AudioSettings {
        float master = 1.0f;
        float music = 1.0f;
        float effects = 1.0f;
        bool muted = false; // silences everything, and keeps the volumes (a mute button)
    };

    // How many threads the engine uses to get a frame done. The engine's own thread is one of them: it does what only it may do (everything you call) and helps with the rest. The others
    // are workers that run the engine's own work, today the physics simulation, and never a line of yours (see docs/threading.md). The number can be changed while the game runs.
    inline constexpr int maximumThreads = 64;

    struct PerformanceSettings {
        // 0 lets the engine choose (the machine's fast cores where it has fast and slow ones, otherwise all its hardware threads), 1 is the engine's own thread alone (nothing runs in parallel: the same work, the same results, in
        // one place, which is what debugging and a measurement of the single-threaded cost want), 2 and more is the engine's thread and that many minus one workers. From 0 to 64.
        // A machine with fewer hardware threads than this asks for is not given more than it has.
        int threads = 0;
    };

    struct EngineSettings {
        GraphicsSettings graphics;
        InputSettings input;
        PhysicsSettings physics;
        AudioSettings audio;
        PerformanceSettings performance;
        DeveloperSettings developer;
    };

    // What this machine supports. Read only; use it to offer only valid choices.
    // Window modes: Windowed, Borderless (an undecorated window as big as the screen) and Fullscreen. On macOS Fullscreen is the system's own
    // full screen (its own Space, the green button of the window), which keeps the screen's native resolution.
    struct Capabilities {
        uint32_t vsyncModes = 0;   // bits: 1 << VsyncMode
        uint32_t windowModes = 0;  // bits: 1 << WindowMode (0 without a window)
        float maxAnisotropy = 1.0f;
        uint32_t msaaSamples = 1;  // bits: bit n is set if anti-aliasing with n samples works (1 | 2 | 4 | 8)

        // The flag of a sample count is the count itself, so a machine that does 1, 2 and 4 has the mask 1 | 2 | 4.
        [[nodiscard]] constexpr bool supportsMsaa(int samples) const
        {
            return (samples == 1 || samples == 2 || samples == 4 || samples == 8) && (msaaSamples & static_cast<uint32_t>(samples)) != 0;
        }
        [[nodiscard]] constexpr bool supports(VsyncMode mode) const { return (vsyncModes & (1u << static_cast<uint32_t>(mode))) != 0; }
        [[nodiscard]] constexpr bool supports(WindowMode mode) const { return (windowModes & (1u << static_cast<uint32_t>(mode))) != 0; }
    };

    // The next mode after `current` that the machine supports, going Off, On, LowLatency and around. For an
    // "option" button that cycles through the choices.
    // How many values each enumeration has: the number of its last value plus one. New values go last, and this follows them.
    namespace detail {
        inline constexpr uint32_t vsyncModeCount = static_cast<uint32_t>(VsyncMode::LowLatency) + 1;
        inline constexpr uint32_t windowModeCount = static_cast<uint32_t>(WindowMode::Fullscreen) + 1;
        inline constexpr uint32_t toneMapperCount = static_cast<uint32_t>(ToneMapper::Linear) + 1;
        inline constexpr uint32_t shadowQualityCount = static_cast<uint32_t>(ShadowQuality::High) + 1;
    } // namespace detail

    [[nodiscard]] constexpr VsyncMode nextVsyncMode(const Capabilities& capabilities, VsyncMode current)
    {
        for (uint32_t step = 1; step <= detail::vsyncModeCount; ++step) {
            const auto candidate = static_cast<VsyncMode>((static_cast<uint32_t>(current) + step) % detail::vsyncModeCount);
            if (capabilities.supports(candidate)) return candidate;
        }
        return current;
    }

    // The next anti-aliasing level after `current` that the machine supports, going 1, 2, 4, 8 and around.
    [[nodiscard]] constexpr int nextMsaaSamples(const Capabilities& capabilities, int current)
    {
        for (const int candidate : {2, 4, 8, 1}) {
            if (candidate > current && capabilities.supportsMsaa(candidate)) return candidate;
        }
        return capabilities.supportsMsaa(1) ? 1 : current; // past the highest: back to the start
    }

    // The next tone mapper after `current`, going Aces, Reinhard, Neutral, Linear and around.
    [[nodiscard]] constexpr ToneMapper nextToneMapper(ToneMapper current)
    {
        return static_cast<ToneMapper>((static_cast<uint32_t>(current) + 1) % detail::toneMapperCount);
    }

    // The next shadow quality after `current`, going Off, Low, Medium, High and around.
    [[nodiscard]] constexpr ShadowQuality nextShadowQuality(ShadowQuality current)
    {
        return static_cast<ShadowQuality>((static_cast<uint32_t>(current) + 1) % detail::shadowQualityCount);
    }

    [[nodiscard]] constexpr WindowMode nextWindowMode(const Capabilities& capabilities, WindowMode current)
    {
        for (uint32_t step = 1; step <= detail::windowModeCount; ++step) {
            const auto candidate = static_cast<WindowMode>((static_cast<uint32_t>(current) + step) % detail::windowModeCount);
            if (capabilities.supports(candidate)) return candidate;
        }
        return current;
    }

    // What Engine::applySettings did.
    struct ApplyResult {
        bool applied = true;    // false if something went wrong (see Lens::lastError())
        bool adjusted = false;  // true if a value was changed to fit what the machine supports; engine->settings() has the result
    };

    // Reads settings from a JSON file. Every key is optional: what the file leaves out keeps its value in `*settings`, keys
    // the engine does not know are ignored, and values that do not fit are limited, not rejected. Returns false (and sets
    // Lens::lastError()) if the file cannot be read or is not valid JSON.
    LENS_API bool loadSettings(const char* path, EngineSettings* settings);

    // Writes settings as JSON. Returns false (and sets Lens::lastError()) if the file cannot be written.
    LENS_API bool saveSettings(const EngineSettings& settings, const char* path);

} // Lens
