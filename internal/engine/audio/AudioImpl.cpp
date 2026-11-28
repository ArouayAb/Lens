#include "engine/audio/AudioImpl.hpp"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include "util/diagnostics/Errors.hpp"
#include "util/diagnostics/Log.hpp"
#include "util/diagnostics/ScopeGuard.hpp"

namespace Lens::Internal {

    namespace {

        constexpr size_t maximumVoices = 64;
        constexpr uint32_t silentSampleRate = 48000; // what the mixer runs at without a device
        constexpr float maximumVolume = 4.0f;
        constexpr float minimumPitch = 0.1f;
        constexpr float maximumPitch = 4.0f;
        constexpr double longestSilentAdvance = 0.25; // seconds of sound mixed and thrown away in one frame, however long the frame was

        float finiteOr(float value, float fallback) { return std::isfinite(value) ? value : fallback; }
        float volumeOf(float volume) { return std::clamp(finiteOr(volume, 1.0f), 0.0f, maximumVolume); }
        float pitchOf(float pitch) { return std::clamp(finiteOr(pitch, 1.0f), minimumPitch, maximumPitch); }
        ma_uint64 millisecondsOf(float seconds) { return static_cast<ma_uint64>(std::clamp(finiteOr(seconds, 0.0f), 0.0f, 3600.0f) * 1000.0f); }

        Vec3 positionOf(const Mat4& matrix) { return {matrix.columns[3].x, matrix.columns[3].y, matrix.columns[3].z}; }

        // miniaudio's own loudness curve for what is far (ma_attenuation_model_linear with a rolloff of 1): 1 up to the minimum distance, 0 from the maximum.
        float distanceGain(float distance, float minimum, float maximum)
        {
            if (maximum <= minimum) return distance <= minimum ? 1.0f : 0.0f;
            return 1.0f - (std::clamp(distance, minimum, maximum) - minimum) / (maximum - minimum);
        }

    } // namespace

    // One voice: miniaudio's sound with what keeps its data alive.
    struct VoiceSlot {
        bool used{false};
        uint32_t generation{1};
        std::unique_ptr<ma_sound> sound;
        bool soundInitialised{false};
        std::unique_ptr<ma_audio_buffer> buffer; // the samples of a sound that is in memory
        bool bufferInitialised{false};
        std::shared_ptr<const SoundPcm> pcm;     // keeps them alive when the sound is released while this voice plays
        std::unique_ptr<SoundStream> stream;     // the file of a streamed sound, for this voice alone
        bool stopping{false};                    // a stop with a fade was asked for
        bool loop{false};
        bool spatial{false};
        float volume{1.0f};
        float minDistance{1.0f};
        float maxDistance{50.0f};
        Vec3 position;
    };

    // What the engine remembers of an entity's AudioSource: its voice, and the values the voice was last set from.
    struct SourceMemory {
        Voice voice;
        AudioSource applied;
        bool seen{false}; // this frame's pass found the entity
    };

    struct AudioState {
        ma_engine engine{};
        ma_sound_group effects{};
        ma_sound_group music{};
        bool engineReady{false};
        bool groupsReady[2]{false, false};
        bool device{false};
        std::array<VoiceSlot, maximumVoices> slots;
        Voice musicVoice;
        Vec3 listenerPosition;
        bool listenerOverridden{false};
        std::unordered_map<uint32_t, SourceMemory> sources;
        std::vector<float> scratch = std::vector<float>(2048);

        AudioState(bool wantDevice)
        {
            ma_engine_config config = ma_engine_config_init();
            config.noDevice = wantDevice ? MA_FALSE : MA_TRUE;
            if (!wantDevice) {
                config.channels = 2;
                config.sampleRate = silentSampleRate;
            }
            ma_result result = ma_engine_init(&config, &engine);
            if (result != MA_SUCCESS && wantDevice) {
                LENS_LOG(warn, "No sound device ({}): the sound goes on without one", ma_result_description(result));
                config.noDevice = MA_TRUE;
                config.channels = 2;
                config.sampleRate = silentSampleRate;
                result = ma_engine_init(&config, &engine);
            } else {
                device = wantDevice;
            }
            if (result != MA_SUCCESS) throw std::runtime_error(std::format("The sound cannot start: {}", ma_result_description(result)));
            engineReady = true;
            if (ma_sound_group_init(&engine, 0, nullptr, &effects) != MA_SUCCESS) throw std::runtime_error("The sound cannot start: no bus for the effects");
            groupsReady[0] = true;
            if (ma_sound_group_init(&engine, 0, nullptr, &music) != MA_SUCCESS) throw std::runtime_error("The sound cannot start: no bus for the music");
            groupsReady[1] = true;
            ma_engine_listener_set_world_up(&engine, 0, 0.0f, 1.0f, 0.0f);
        }

        ~AudioState()
        {
            for (VoiceSlot& slot : slots) free(slot);
            if (groupsReady[1]) ma_sound_group_uninit(&music);
            if (groupsReady[0]) ma_sound_group_uninit(&effects);
            if (engineReady) ma_engine_uninit(&engine); // stops the device, and with it the thread that mixes
        }

        // Lets go of a voice's miniaudio parts, sound first (it reads the data), and makes every Voice handle that named it stale.
        void free(VoiceSlot& slot)
        {
            if (slot.soundInitialised) ma_sound_uninit(slot.sound.get());
            if (slot.bufferInitialised) ma_audio_buffer_uninit(slot.buffer.get());
            const uint32_t generation = slot.generation;
            slot = VoiceSlot{};
            slot.generation = generation + 1;
        }

        static Voice handleOf(size_t index, const VoiceSlot& slot) { return Voice{static_cast<uint32_t>(index), slot.generation}; }

        VoiceSlot* find(Voice voice)
        {
            if (!voice.valid() || voice.index >= slots.size()) return nullptr;
            VoiceSlot& slot = slots[voice.index];
            return slot.used && slot.generation == voice.generation ? &slot : nullptr;
        }
        const VoiceSlot* find(Voice voice) const { return const_cast<AudioState*>(this)->find(voice); }

        // Whether the voice makes sound now: it has not ended and was not told to stop.
        static bool sounding(const VoiceSlot& slot)
        {
            return slot.used && !slot.stopping && ma_sound_is_playing(slot.sound.get()) && !ma_sound_at_end(slot.sound.get());
        }
        // Whether it still takes a place: playing, or fading out.
        static bool occupying(const VoiceSlot& slot)
        {
            return slot.used && ma_sound_is_playing(slot.sound.get()) && !ma_sound_at_end(slot.sound.get());
        }

        // Voices that ended are let go of.
        void sweep()
        {
            for (VoiceSlot& slot : slots) {
                if (slot.used && !occupying(slot)) free(slot);
            }
        }

        // How loud a voice is to the listener, roughly: for choosing the one to give up.
        float loudness(const VoiceSlot& slot) const
        {
            float gain = slot.volume;
            if (slot.spatial) {
                const Vec3 offset{slot.position.x - listenerPosition.x, slot.position.y - listenerPosition.y, slot.position.z - listenerPosition.z};
                gain *= distanceGain(std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z), slot.minDistance, slot.maxDistance);
            }
            return gain;
        }

        // A free place: after letting go of what ended, or else the one of the quietest voice that does not loop.
        size_t acquire()
        {
            sweep();
            for (size_t i = 0; i < slots.size(); ++i) {
                if (!slots[i].used) return i;
            }
            size_t victim = slots.size();
            float quietest = std::numeric_limits<float>::max();
            for (size_t i = 0; i < slots.size(); ++i) {
                if (slots[i].loop && !slots[i].stopping) continue;
                const float loud = slots[i].stopping ? -1.0f : loudness(slots[i]); // one that is fading out is the first to go
                if (loud < quietest) {
                    quietest = loud;
                    victim = i;
                }
            }
            if (victim == slots.size()) throw std::runtime_error(std::format("{} sounds are playing and every one of them loops: this one is not played", maximumVoices));
            free(slots[victim]);
            return victim;
        }
    };

    AudioImpl::AudioImpl(SceneImpl& scene, const AssetsImpl& assets, bool wantDevice) : scene_(scene), assets_(assets), state_(std::make_unique<AudioState>(wantDevice))
    {
        LENS_LOG(info, "Audio started: {}, {} Hz", state_->device ? "with a sound device" : "without a sound device", sampleRate());
    }

    AudioImpl::~AudioImpl() = default;

    uint32_t AudioImpl::sampleRate() const { return ma_engine_get_sample_rate(&state_->engine); }
    bool AudioImpl::hasOutput() const { return state_->device; }

    size_t AudioImpl::render(float* out, size_t frames)
    {
        if (state_->device || out == nullptr) return 0;
        ma_uint64 read = 0;
        ma_engine_read_pcm_frames(&state_->engine, out, frames, &read);
        return static_cast<size_t>(read);
    }

    // --- Starting voices --------------------------------------------------------------------------------------

    namespace {

        Voice startVoice(AudioState& state, const AssetsImpl& assets, SoundHandle handle, const PlayOptions& options, bool spatial, const Vec3& position,
                         bool music, float fadeInSeconds);

    } // namespace

    Voice AudioImpl::play(SoundHandle sound, const PlayOptions& options)
    {
        thread_.check("Audio::play");
        return guarded(Voice{}, [&] { return startVoice(*state_, assets_, sound, options, false, {}, false, 0.0f); });
    }

    Voice AudioImpl::playAt(SoundHandle sound, const Vec3& position, const PlayOptions& options)
    {
        thread_.check("Audio::playAt");
        return guarded(Voice{}, [&] { return startVoice(*state_, assets_, sound, options, true, position, false, 0.0f); });
    }

    namespace {

        Voice startVoice(AudioState& state, const AssetsImpl& assets, SoundHandle handle, const PlayOptions& options, bool spatial, const Vec3& position,
                         bool music, float fadeInSeconds)
        {
            const SoundData& data = assets.sound(handle); // throws for a handle that finds nothing
            const size_t index = state.acquire();
            VoiceSlot& slot = state.slots[index];
            { // the slot is given back if anything in here fails
                const auto rollback = onFailure([&] { state.free(slot); });
                slot.sound = std::make_unique<ma_sound>();
                ma_data_source* source = nullptr;
                if (data.streamed()) {
                    slot.stream = SoundStream::open(data.path);
                    source = static_cast<ma_data_source*>(slot.stream->dataSource());
                } else {
                    slot.pcm = data.pcm;
                    slot.buffer = std::make_unique<ma_audio_buffer>();
                    ma_audio_buffer_config config = ma_audio_buffer_config_init(ma_format_f32, data.pcm->info.channels, data.pcm->info.frames, data.pcm->samples.data(), nullptr);
                    config.sampleRate = data.pcm->info.sampleRate;
                    if (ma_audio_buffer_init(&config, slot.buffer.get()) != MA_SUCCESS) throw std::runtime_error("the sound cannot be played (no memory)");
                    slot.bufferInitialised = true;
                    source = slot.buffer.get(); // an audio buffer is a data source
                }
                const ma_uint32 flags = spatial ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION;
                ma_sound_group* group = music || options.bus == AudioBus::Music ? &state.music : &state.effects;
                const ma_result result = ma_sound_init_from_data_source(&state.engine, source, flags, group, slot.sound.get());
                if (result != MA_SUCCESS) throw std::runtime_error(std::format("the sound cannot be played ({})", ma_result_description(result)));
                slot.soundInitialised = true;
            }

            ma_sound* sound = slot.sound.get();
            slot.used = true;
            slot.loop = options.loop;
            slot.spatial = spatial;
            slot.volume = volumeOf(options.volume);
            slot.position = position;
            slot.minDistance = std::max(finiteOr(options.minDistance, 1.0f), 0.0f);
            slot.maxDistance = std::max(finiteOr(options.maxDistance, 50.0f), slot.minDistance);
            ma_sound_set_looping(sound, options.loop ? MA_TRUE : MA_FALSE);
            ma_sound_set_pitch(sound, pitchOf(options.pitch));
            ma_sound_set_volume(sound, slot.volume);
            if (spatial) {
                ma_sound_set_attenuation_model(sound, ma_attenuation_model_linear);
                ma_sound_set_rolloff(sound, 1.0f);
                ma_sound_set_min_distance(sound, slot.minDistance);
                ma_sound_set_max_distance(sound, slot.maxDistance);
                ma_sound_set_doppler_factor(sound, 0.0f); // no Doppler (see docs/audio.md)
                ma_sound_set_position(sound, position.x, position.y, position.z);
            }
            if (fadeInSeconds > 0.0f) ma_sound_set_fade_in_milliseconds(sound, 0.0f, slot.volume, millisecondsOf(fadeInSeconds));
            ma_sound_start(sound);
            return AudioState::handleOf(index, slot);
        }

    } // namespace

    // --- Changing and stopping voices --------------------------------------------------------------------------

    bool AudioImpl::stop(Voice voice, float fadeSeconds)
    {
        thread_.check("Audio::stop");
        return guarded(false, [&] {
            VoiceSlot* slot = state_->find(voice);
            if (slot == nullptr || !AudioState::occupying(*slot)) throw std::invalid_argument("stop: the voice has ended, or never was");
            if (fadeSeconds > 0.0f && !slot->stopping) {
                ma_sound_stop_with_fade_in_milliseconds(slot->sound.get(), millisecondsOf(fadeSeconds));
                slot->stopping = true;
            } else if (fadeSeconds <= 0.0f) {
                state_->free(*slot);
            }
            return true;
        });
    }

    bool AudioImpl::isPlaying(Voice voice) const
    {
        const VoiceSlot* slot = state_->find(voice);
        return slot != nullptr && AudioState::sounding(*slot);
    }

    bool AudioImpl::setVolume(Voice voice, float volume)
    {
        thread_.check("Audio::setVolume");
        return guarded(false, [&] {
            VoiceSlot* slot = state_->find(voice);
            if (slot == nullptr || !AudioState::occupying(*slot)) throw std::invalid_argument("setVolume: the voice has ended, or never was");
            slot->volume = volumeOf(volume);
            ma_sound_set_volume(slot->sound.get(), slot->volume);
            return true;
        });
    }

    bool AudioImpl::setPitch(Voice voice, float pitch)
    {
        thread_.check("Audio::setPitch");
        return guarded(false, [&] {
            VoiceSlot* slot = state_->find(voice);
            if (slot == nullptr || !AudioState::occupying(*slot)) throw std::invalid_argument("setPitch: the voice has ended, or never was");
            ma_sound_set_pitch(slot->sound.get(), pitchOf(pitch));
            return true;
        });
    }

    bool AudioImpl::setPosition(Voice voice, const Vec3& position)
    {
        thread_.check("Audio::setPosition");
        return guarded(false, [&] {
            VoiceSlot* slot = state_->find(voice);
            if (slot == nullptr || !AudioState::occupying(*slot)) throw std::invalid_argument("setPosition: the voice has ended, or never was");
            if (!slot->spatial) throw std::invalid_argument("setPosition: the voice was made with play, it has no place (use playAt)");
            slot->position = position;
            ma_sound_set_position(slot->sound.get(), position.x, position.y, position.z);
            return true;
        });
    }

    void AudioImpl::stopAll()
    {
        thread_.check("Audio::stopAll");
        for (VoiceSlot& slot : state_->slots) {
            if (slot.used) state_->free(slot);
        }
        state_->musicVoice = Voice{};
    }

    size_t AudioImpl::playingCount() const
    {
        size_t count = 0;
        for (const VoiceSlot& slot : state_->slots) {
            if (AudioState::occupying(slot)) ++count;
        }
        return count;
    }

    // --- Music --------------------------------------------------------------------------------------------------

    Voice AudioImpl::playMusic(SoundHandle sound, const MusicOptions& options)
    {
        thread_.check("Audio::playMusic");
        return guarded(Voice{}, [&] {
            const float fade = std::max(finiteOr(options.fadeSeconds, 0.0f), 0.0f);
            PlayOptions play;
            play.volume = options.volume;
            play.loop = options.loop;
            play.bus = AudioBus::Music;
            const Voice previous = state_->musicVoice;
            const Voice voice = startVoice(*state_, assets_, sound, play, false, {}, true, fade); // fails first, so the old music is not lost for nothing
            // The old music goes after the new one has a place (so it cannot take it).
            if (previous.valid()) {
                if (VoiceSlot* old = state_->find(previous); old != nullptr && AudioState::occupying(*old)) {
                    if (fade > 0.0f) {
                        ma_sound_stop_with_fade_in_milliseconds(old->sound.get(), millisecondsOf(fade));
                        old->stopping = true;
                    } else {
                        state_->free(*old);
                    }
                }
            }
            state_->musicVoice = voice;
            return voice;
        });
    }

    void AudioImpl::stopMusic(float fadeSeconds)
    {
        thread_.check("Audio::stopMusic");
        if (VoiceSlot* slot = state_->find(state_->musicVoice); slot != nullptr && AudioState::occupying(*slot)) {
            if (fadeSeconds > 0.0f) {
                ma_sound_stop_with_fade_in_milliseconds(slot->sound.get(), millisecondsOf(fadeSeconds));
                slot->stopping = true;
            } else {
                state_->free(*slot);
            }
        }
        state_->musicVoice = Voice{};
    }

    Voice AudioImpl::music() const
    {
        const VoiceSlot* slot = state_->find(state_->musicVoice);
        return slot != nullptr && AudioState::sounding(*slot) ? state_->musicVoice : Voice{};
    }

    // --- The listener -------------------------------------------------------------------------------------------

    void AudioImpl::setListener(const Vec3& position, const Vec3& forward, const Vec3& up)
    {
        thread_.check("Audio::setListener");
        const auto length = [](const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
        guardedVoid([&] {
            const float forwardLength = length(forward);
            const float upLength = length(up);
            if (!std::isfinite(forwardLength) || forwardLength < 1e-6f || !std::isfinite(upLength) || upLength < 1e-6f || !std::isfinite(length(position))) {
                throw std::invalid_argument("setListener needs a position, and a forward and an up direction that are not zero");
            }
            state_->listenerOverridden = true;
            state_->listenerPosition = position;
            ma_engine_listener_set_position(&state_->engine, 0, position.x, position.y, position.z);
            ma_engine_listener_set_direction(&state_->engine, 0, forward.x / forwardLength, forward.y / forwardLength, forward.z / forwardLength);
            ma_engine_listener_set_world_up(&state_->engine, 0, up.x / upLength, up.y / upLength, up.z / upLength);
        });
    }

    void AudioImpl::useCameraAsListener()
    {
        thread_.check("Audio::useCameraAsListener");
        state_->listenerOverridden = false;
    }

    // --- The sources of the entities ----------------------------------------------------------------------------

    namespace {

        PlayOptions optionsOf(const AudioSource& source)
        {
            PlayOptions options;
            options.volume = source.volume;
            options.pitch = source.pitch;
            options.loop = source.loop;
            options.bus = source.bus;
            options.minDistance = source.minDistance;
            options.maxDistance = source.maxDistance;
            return options;
        }

    } // namespace

    bool AudioImpl::playSource(EntityId entity)
    {
        thread_.check("Audio::playSource");
        return guarded(false, [&] {
            const AudioSource* part = scene_.component<AudioSource>(entity);
            if (part == nullptr) throw std::invalid_argument("playSource: the entity does not exist or has no AudioSource");
            SourceMemory& memory = state_->sources[entity.id];
            if (VoiceSlot* old = state_->find(memory.voice); old != nullptr) state_->free(*old);
            const Vec3 where = positionOf(scene_.worldMatrix(entity));
            memory.voice = startVoice(*state_, assets_, part->sound, optionsOf(*part), part->spatial, where, false, 0.0f);
            memory.applied = *part;
            memory.seen = true;
            return true;
        });
    }

    bool AudioImpl::stopSource(EntityId entity)
    {
        thread_.check("Audio::stopSource");
        return guarded(false, [&] {
            if (!scene_.has<AudioSource>(entity)) throw std::invalid_argument("stopSource: the entity does not exist or has no AudioSource");
            const auto found = state_->sources.find(entity.id);
            if (found == state_->sources.end()) return true; // nothing was playing
            if (VoiceSlot* slot = state_->find(found->second.voice); slot != nullptr) state_->free(*slot);
            found->second.voice = Voice{};
            return true;
        });
    }

    bool AudioImpl::isSourcePlaying(EntityId entity) const
    {
        const auto found = state_->sources.find(entity.id);
        return found != state_->sources.end() && scene_.has<AudioSource>(entity) && isPlaying(found->second.voice);
    }

    // --- Once a frame -----------------------------------------------------------------------------------------

    void AudioImpl::update(double deltaTime, const AudioSettings& settings)
    {
        AudioState& state = *state_;

        // The volumes of the settings.
        const auto level = [](float value) { return std::clamp(finiteOr(value, 1.0f), 0.0f, 1.0f); };
        ma_engine_set_volume(&state.engine, settings.muted ? 0.0f : level(settings.master));
        ma_sound_group_set_volume(&state.effects, level(settings.effects));
        ma_sound_group_set_volume(&state.music, level(settings.music));

        // The listener follows the active camera, unless the game has put it somewhere.
        if (!state.listenerOverridden) {
            const EntityId camera = scene_.activeCamera();
            if (!camera.isNull() && scene_.exists(camera)) {
                const Transform world = scene_.worldTransform(camera);
                const Vec3 forward = world.forward();
                const Vec3 up = world.up();
                state.listenerPosition = world.position;
                ma_engine_listener_set_position(&state.engine, 0, world.position.x, world.position.y, world.position.z);
                ma_engine_listener_set_direction(&state.engine, 0, forward.x, forward.y, forward.z);
                ma_engine_listener_set_world_up(&state.engine, 0, up.x, up.y, up.z);
            }
        }

        syncSources();

        // Without a device nobody pulls the mixed sound; do it here, so that time goes by for the voices.
        state.sweep();
        if (!state.device && deltaTime > 0.0 && playingCount() > 0) {
            const double seconds = std::min(deltaTime, longestSilentAdvance);
            auto remaining = static_cast<size_t>(seconds * sampleRate());
            const size_t chunk = state.scratch.size() / 2;
            while (remaining > 0) {
                const size_t frames = std::min(remaining, chunk);
                if (render(state.scratch.data(), frames) == 0) break;
                remaining -= frames;
            }
            state.sweep();
        }
    }

    // The AudioSource parts: a voice for every one that is set to play, following its entity; and none for a part or an entity that is gone.
    void AudioImpl::syncSources()
    {
        AudioState& state = *state_;
        for (auto& [id, memory] : state.sources) memory.seen = false;

        auto view = scene_.registry().view<AudioSource>();
        for (const entt::entity handle : view) {
            const EntityId entity{static_cast<uint32_t>(handle)};
            const AudioSource& part = view.get<AudioSource>(handle);
            const bool isNew = !state.sources.contains(entity.id);
            SourceMemory& memory = state.sources[entity.id];
            memory.seen = true;
            VoiceSlot* slot = state.find(memory.voice);
            if (slot != nullptr && !AudioState::occupying(*slot)) slot = nullptr; // it ended; a source that has played is not played again by itself

            if (isNew) {
                memory.applied = part;
                if (part.playOnStart && part.sound.valid()) {
                    guardedVoid([&] {
                        memory.voice = startVoice(state, assets_, part.sound, optionsOf(part), part.spatial, positionOf(scene_.worldMatrix(entity)), false, 0.0f);
                    });
                }
                continue;
            }
            if (slot == nullptr) {
                memory.applied = part;
                continue;
            }

            if (part.sound != memory.applied.sound || part.bus != memory.applied.bus || part.spatial != memory.applied.spatial) {
                // Another sound, or another way to reach the ears: start again.
                state.free(*slot);
                guardedVoid([&] {
                    memory.voice = startVoice(state, assets_, part.sound, optionsOf(part), part.spatial, positionOf(scene_.worldMatrix(entity)), false, 0.0f);
                });
            } else {
                ma_sound* sound = slot->sound.get();
                if (part.volume != memory.applied.volume) {
                    slot->volume = volumeOf(part.volume);
                    ma_sound_set_volume(sound, slot->volume);
                }
                if (part.pitch != memory.applied.pitch) ma_sound_set_pitch(sound, pitchOf(part.pitch));
                if (part.loop != memory.applied.loop) {
                    slot->loop = part.loop;
                    ma_sound_set_looping(sound, part.loop ? MA_TRUE : MA_FALSE);
                }
                if (slot->spatial) {
                    if (part.minDistance != memory.applied.minDistance || part.maxDistance != memory.applied.maxDistance) {
                        slot->minDistance = std::max(finiteOr(part.minDistance, 1.0f), 0.0f);
                        slot->maxDistance = std::max(finiteOr(part.maxDistance, 50.0f), slot->minDistance);
                        ma_sound_set_min_distance(sound, slot->minDistance);
                        ma_sound_set_max_distance(sound, slot->maxDistance);
                    }
                    slot->position = positionOf(scene_.worldMatrix(entity));
                    ma_sound_set_position(sound, slot->position.x, slot->position.y, slot->position.z);
                }
            }
            memory.applied = part;
        }

        // What was not seen: the entity or its part is gone, and its voice with it.
        for (auto it = state.sources.begin(); it != state.sources.end();) {
            if (!it->second.seen) {
                if (VoiceSlot* slot = state.find(it->second.voice); slot != nullptr) state.free(*slot);
                it = state.sources.erase(it);
            } else {
                ++it;
            }
        }
    }

} // Lens::Internal
