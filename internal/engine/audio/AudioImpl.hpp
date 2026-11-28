#pragma once

#include <lens/audio/Audio.hpp>
#include <lens/app/Settings.hpp>
#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // The Audio interface over miniaudio's engine: the voices (at most 64 at a time), the two buses, the listener, and the AudioSource parts of the scene.
    //
    // Without a sound device (a headless engine, or a machine that has none) the mixer is the same, but nobody pulls from it, so the engine does it once a
    // frame: update() mixes as much sound as the frame took and throws it away. Voices start, take their time and end whatever the machine is. `render` is
    // for tests: it mixes a number of frames and gives them to the caller (without a device only, a device has its own thread that reads them).
    //
    // With a device, miniaudio's own thread mixes. It only reads the numbers this class sets (volume, place, ...), which miniaudio keeps atomic, and it never
    // calls anything of the game.
    struct AudioState; // miniaudio's engine and the voices; in the .cpp, so that only that file includes miniaudio

    class AudioImpl final : public Audio, Immovable {
    public:
        // The scene (for the listener and the sources) and the assets (for the sounds) must outlive this. A device that cannot be opened is not an error:
        // the audio goes on without one.
        AudioImpl(SceneImpl& scene, const AssetsImpl& assets, bool wantDevice);
        ~AudioImpl();

        // Once a frame, after the entities have run: the settings' volumes, the listener, the entities' sources, and the voices that ended are let go.
        void update(double deltaTime, const AudioSettings& settings);

        // Mixes `frames` frames of stereo (two floats each) into `out`, as the device would. 0 and nothing written with a device.
        size_t render(float* out, size_t frames);
        [[nodiscard]] uint32_t sampleRate() const;

        // --- Audio interface ---------------------------------------------------------------------------------
        Voice play(SoundHandle sound, const PlayOptions& options) override;
        Voice playAt(SoundHandle sound, const Vec3& position, const PlayOptions& options) override;
        bool stop(Voice voice, float fadeSeconds) override;
        bool isPlaying(Voice voice) const override;
        bool setVolume(Voice voice, float volume) override;
        bool setPitch(Voice voice, float pitch) override;
        bool setPosition(Voice voice, const Vec3& position) override;
        Voice playMusic(SoundHandle sound, const MusicOptions& options) override;
        void stopMusic(float fadeSeconds) override;
        Voice music() const override;
        void stopAll() override;
        size_t playingCount() const override;
        bool playSource(EntityId entity) override;
        bool stopSource(EntityId entity) override;
        bool isSourcePlaying(EntityId entity) const override;
        void setListener(const Vec3& position, const Vec3& forward, const Vec3& up) override;
        void useCameraAsListener() override;
        bool hasOutput() const override;
        using Audio::play;
        using Audio::playAt;
        using Audio::stop;
        using Audio::playMusic;
        using Audio::stopMusic;

    private:
        void syncSources();

        ThreadGuard thread_; // every call comes from the thread that made the audio
        SceneImpl& scene_;
        const AssetsImpl& assets_;
        std::unique_ptr<AudioState> state_;
    };

} // Lens::Internal
