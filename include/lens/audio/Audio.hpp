#pragma once

#include <cstddef>
#include <cstdint>
#include <lens/Handles.hpp>
#include <lens/core/Vec3.hpp>

// Sound. A sound is an asset (Assets::loadSound); playing it makes a voice, which you can change or stop while it plays. Sounds can also be put on entities
// (the AudioSource part): they then play from where the entity is. See docs/audio.md.
//
//     SoundHandle coin = engine->assets().loadSound("coin.ogg");
//     engine->audio().play(coin);                                         // flat: the same in both ears (menus, pickups, music)
//     engine->audio().playAt(boom, {10, 0, 3}, {.maxDistance = 80});      // in the world: louder near, to the left or right of the listener
//     engine->audio().playMusic(theme, {.fadeSeconds = 2});               // loops, and fades over the music that was playing

namespace Lens {

    // Every voice goes through one of two buses, each with its own volume in the settings (EngineSettings::audio), for the sliders of an options menu.
    enum class AudioBus : uint8_t { Effects, Music };

    struct PlayOptions {
        float volume = 1.0f;       // 0 is silent, 1 is as the sound was made, up to 4 is louder
        float pitch = 1.0f;        // the speed: 2 is an octave higher and twice as fast, 0.5 an octave lower and half as fast (from 0.1 to 4)
        bool loop = false;         // plays again and again until it is stopped
        AudioBus bus = AudioBus::Effects;
        float minDistance = 1.0f;  // playAt: at this distance from the listener, or closer, the sound is as loud as it can be
        float maxDistance = 50.0f; // playAt: the sound fades with the distance, and is silent from here on
    };

    struct MusicOptions {
        float volume = 1.0f;
        bool loop = true;
        float fadeSeconds = 1.0f;  // the music that was playing fades out and this one fades in over this time (0 switches at once)
    };

    // The sound of the engine. Every call comes from the thread that made the engine, like the rest; the mixing runs on a thread of its own and never calls
    // your code. A machine without a sound device (or an engine made without one, see AudioConfig) plays nothing, but everything else works the same: voices
    // start, take their time and end.
    //
    // Rules:
    // * At most 64 voices play at once. A new one over the limit takes the place of the quietest one that does not loop; if every voice loops, it is not played.
    // * A Voice that has ended, or never was, is found out and reported; it is never taken for a newer voice.
    // * A failed call returns an invalid Voice or false, and Lens::lastError() says why.
    class Audio {
    public:
        // Plays a sound from the beginning. The same in both ears.
        virtual Voice play(SoundHandle sound, const PlayOptions& options) = 0;
        // Plays a sound from a place in the world. What is heard follows the listener: the camera of the scene (the active one) unless setListener says otherwise.
        // A voice that is not at the listener's place gets quieter with the distance, and is heard from the side where it is.
        virtual Voice playAt(SoundHandle sound, const Vec3& position, const PlayOptions& options) = 0;

        // A fade of 0 stops at once; more than that lowers the volume to nothing over that time and then stops. False for a voice that has ended.
        virtual bool stop(Voice voice, float fadeSeconds) = 0;
        [[nodiscard]] virtual bool isPlaying(Voice voice) const = 0; // false once it has ended or was stopped
        virtual bool setVolume(Voice voice, float volume) = 0;
        virtual bool setPitch(Voice voice, float pitch) = 0;
        virtual bool setPosition(Voice voice, const Vec3& position) = 0; // for a voice made with playAt, which moves with what makes the sound

        // Plays a sound as the music: on the Music bus, looping by default. The music that was playing fades out. Only one music plays at a time.
        virtual Voice playMusic(SoundHandle sound, const MusicOptions& options) = 0;
        virtual void stopMusic(float fadeSeconds) = 0;
        [[nodiscard]] virtual Voice music() const = 0; // the music voice, invalid when there is none

        virtual void stopAll() = 0;
        [[nodiscard]] virtual size_t playingCount() const = 0; // voices playing now (those that are fading out count)

        // Entities with an AudioSource (see Components.hpp): play, stop and ask. The engine starts a source that has `playOnStart` the frame it is seen, and
        // stops it when its entity or its part goes away. False for an entity that has no AudioSource, or whose sound cannot be played.
        virtual bool playSource(EntityId entity) = 0; // from the beginning, also when it is playing
        virtual bool stopSource(EntityId entity) = 0;
        [[nodiscard]] virtual bool isSourcePlaying(EntityId entity) const = 0;

        // Where the listener is. Without a call, it is the active camera's place and way. After one, it stays where it was told until useCameraAsListener().
        virtual void setListener(const Vec3& position, const Vec3& forward, const Vec3& up) = 0;
        virtual void useCameraAsListener() = 0;

        // Whether a sound device is open and what is played is heard. False on a machine without one, or when the engine was made without (AudioConfig).
        [[nodiscard]] virtual bool hasOutput() const = 0;

        // Conveniences that live in this header and run in your program.
        Voice play(SoundHandle sound) { return play(sound, PlayOptions{}); }
        Voice playAt(SoundHandle sound, const Vec3& position) { return playAt(sound, position, PlayOptions{}); }
        bool stop(Voice voice) { return stop(voice, 0.0f); }
        Voice playMusic(SoundHandle sound) { return playMusic(sound, MusicOptions{}); }
        void stopMusic() { stopMusic(0.0f); }

    protected:
        ~Audio() = default; // owned by the Engine
    };

} // Lens
