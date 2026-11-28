// This file holds the code of miniaudio (one header, MINIAUDIO_IMPLEMENTATION) and talks to stb_vorbis. Nothing else includes more of them than their declarations.
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

#include "engine/assets/SoundFile.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>

namespace Lens::Internal {

    namespace {

        [[noreturn]] void fail(const std::filesystem::path& path, const std::string& problem)
        {
            throw std::runtime_error(std::format("Sound file {} {}", path.string(), problem));
        }

        bool startsWithOgg(const std::filesystem::path& path)
        {
            std::FILE* file = std::fopen(path.string().c_str(), "rb");
            if (file == nullptr) return false;
            char magic[4]{};
            const size_t read = std::fread(magic, 1, sizeof magic, file);
            std::fclose(file);
            return read == sizeof magic && std::memcmp(magic, "OggS", 4) == 0;
        }

        void checkInfo(const std::filesystem::path& path, const SoundInfo& info)
        {
            if (info.channels == 0 || info.channels > maximumSoundChannels) {
                fail(path, std::format("has {} channels (1 to {} are supported)", info.channels, maximumSoundChannels));
            }
            if (info.sampleRate < minimumSoundRate || info.sampleRate > maximumSoundRate) {
                fail(path, std::format("plays at {} frames a second (from {} to {} are supported)", info.sampleRate, minimumSoundRate, maximumSoundRate));
            }
        }

        // --- Ogg Vorbis as a miniaudio data source ---------------------------------------------------------------------
        // miniaudio does not read Ogg Vorbis; this makes stb_vorbis one of its data sources, so that streaming, looping and seeking work as for the other formats.
        struct VorbisSource {
            ma_data_source_base base; // first: a ma_data_source* is a pointer to this
            stb_vorbis* vorbis{nullptr};
            SoundInfo info;
            uint64_t cursor{0};
        };

        ma_result vorbisRead(ma_data_source* source, void* out, ma_uint64 frameCount, ma_uint64* framesRead)
        {
            auto* self = static_cast<VorbisSource*>(source);
            ma_uint64 total = 0;
            auto* floats = static_cast<float*>(out);
            while (total < frameCount) {
                const ma_uint64 wanted = std::min<ma_uint64>(frameCount - total, 4096);
                const int got = stb_vorbis_get_samples_float_interleaved(self->vorbis, static_cast<int>(self->info.channels), floats + total * self->info.channels,
                                                                         static_cast<int>(wanted * self->info.channels));
                if (got <= 0) break;
                total += static_cast<ma_uint64>(got);
            }
            self->cursor += total;
            if (framesRead != nullptr) *framesRead = total;
            return total == 0 && frameCount > 0 ? MA_AT_END : MA_SUCCESS;
        }

        ma_result vorbisSeek(ma_data_source* source, ma_uint64 frameIndex)
        {
            auto* self = static_cast<VorbisSource*>(source);
            if (frameIndex > self->info.frames) return MA_INVALID_ARGS;
            if (stb_vorbis_seek(self->vorbis, static_cast<unsigned int>(frameIndex)) == 0) return MA_ERROR;
            self->cursor = frameIndex;
            return MA_SUCCESS;
        }

        ma_result vorbisFormat(ma_data_source* source, ma_format* format, ma_uint32* channels, ma_uint32* sampleRate, ma_channel* channelMap, size_t channelMapCap)
        {
            const auto* self = static_cast<VorbisSource*>(source);
            *format = ma_format_f32;
            *channels = self->info.channels;
            *sampleRate = self->info.sampleRate;
            if (channelMap != nullptr) ma_channel_map_init_standard(ma_standard_channel_map_default, channelMap, channelMapCap, self->info.channels);
            return MA_SUCCESS;
        }

        ma_result vorbisCursor(ma_data_source* source, ma_uint64* cursor)
        {
            *cursor = static_cast<VorbisSource*>(source)->cursor;
            return MA_SUCCESS;
        }

        ma_result vorbisLength(ma_data_source* source, ma_uint64* length)
        {
            *length = static_cast<VorbisSource*>(source)->info.frames;
            return MA_SUCCESS;
        }

        constexpr ma_data_source_vtable vorbisVtable = {vorbisRead, vorbisSeek, vorbisFormat, vorbisCursor, vorbisLength, nullptr, 0};

    } // namespace

    // An open file: either a Vorbis source or a miniaudio decoder, with what is known about it.
    struct SoundStream::State {
        std::filesystem::path path;
        SoundInfo info;
        bool vorbis{false};
        VorbisSource ogg;
        ma_decoder decoder{};
        bool initialised{false}; // the miniaudio parts below were made and need undoing

        ~State()
        {
            if (initialised) {
                if (vorbis) ma_data_source_uninit(&ogg.base);
                else ma_decoder_uninit(&decoder);
            }
            if (ogg.vorbis != nullptr) stb_vorbis_close(ogg.vorbis);
        }

        ma_data_source* source() { return vorbis ? static_cast<ma_data_source*>(&ogg) : static_cast<ma_data_source*>(&decoder); }
    };

    SoundStream::SoundStream(std::unique_ptr<State> state) : state_(std::move(state)) {}
    SoundStream::~SoundStream() = default;
    const SoundInfo& SoundStream::info() const noexcept { return state_->info; }
    void* SoundStream::dataSource() noexcept { return state_->source(); }

    std::unique_ptr<SoundStream> SoundStream::open(const std::filesystem::path& path)
    {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) fail(path, "cannot be read (it is not a file)");

        auto state = std::make_unique<State>();
        state->path = path;
        if (startsWithOgg(path)) {
            state->vorbis = true;
            int vorbisError = 0;
            state->ogg.vorbis = stb_vorbis_open_filename(path.string().c_str(), &vorbisError, nullptr);
            if (state->ogg.vorbis == nullptr) fail(path, std::format("is not valid Ogg Vorbis (stb_vorbis error {})", vorbisError));
            const stb_vorbis_info vorbisInfo = stb_vorbis_get_info(state->ogg.vorbis);
            state->info.channels = static_cast<uint32_t>(std::max(vorbisInfo.channels, 0));
            state->info.sampleRate = vorbisInfo.sample_rate;
            state->info.frames = static_cast<uint64_t>(std::max<stb_vorbis_int64>(stb_vorbis_stream_length_in_samples64(state->ogg.vorbis), 0));
            state->ogg.info = state->info;
            checkInfo(path, state->info);
            ma_data_source_config config = ma_data_source_config_init();
            config.vtable = &vorbisVtable;
            if (ma_data_source_init(&config, &state->ogg.base) != MA_SUCCESS) fail(path, "cannot be opened");
            state->initialised = true;
        } else {
            ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0); // the file's own channels and rate
            const ma_result result = ma_decoder_init_file(path.string().c_str(), &config, &state->decoder);
            if (result != MA_SUCCESS) fail(path, std::format("cannot be read as WAV, MP3, FLAC or Ogg Vorbis ({})", ma_result_description(result)));
            state->initialised = true;
            ma_format format;
            ma_decoder_get_data_format(&state->decoder, &format, &state->info.channels, &state->info.sampleRate, nullptr, 0);
            ma_uint64 length = 0;
            ma_decoder_get_length_in_pcm_frames(&state->decoder, &length);
            state->info.frames = length;
            checkInfo(path, state->info);
        }
        return std::unique_ptr<SoundStream>(new SoundStream(std::move(state)));
    }

    namespace {

        // Reads every frame of an open stream, up to `limit` samples (a sound that is longer is refused). With a null `out` it only counts.
        uint64_t drain(SoundStream& stream, const std::filesystem::path& path, std::vector<float>* out, uint64_t limit)
        {
            const SoundInfo& info = stream.info();
            auto* source = static_cast<ma_data_source*>(stream.dataSource());
            std::vector<float> chunk(4096ull * info.channels);
            uint64_t frames = 0;
            for (;;) {
                ma_uint64 read = 0;
                const ma_result result = ma_data_source_read_pcm_frames(source, chunk.data(), 4096, &read);
                if (read > 0) {
                    frames += read;
                    if (frames * info.channels > limit) fail(path, "is too long to be decoded whole (load it with the stream option)");
                    if (out != nullptr) out->insert(out->end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(read * info.channels));
                }
                if (result == MA_AT_END || read == 0) break;
                if (result != MA_SUCCESS) fail(path, std::format("is damaged ({})", ma_result_description(result)));
            }
            return frames;
        }

    } // namespace

    SoundInfo probeSoundFile(const std::filesystem::path& path)
    {
        auto stream = SoundStream::open(path);
        SoundInfo info = stream->info();
        if (info.frames == 0) info.frames = drain(*stream, path, nullptr, ~uint64_t{0}); // a format that does not say how long it is: count
        if (info.frames == 0) fail(path, "has no sound in it");
        return info;
    }

    std::shared_ptr<const SoundPcm> decodeSoundFile(const std::filesystem::path& path)
    {
        auto stream = SoundStream::open(path);
        auto pcm = std::make_shared<SoundPcm>();
        pcm->info = stream->info();
        if (pcm->info.frames * pcm->info.channels > maximumDecodedSamples) fail(path, "is too long to be decoded whole (load it with the stream option)");
        pcm->samples.reserve(static_cast<size_t>(pcm->info.frames * pcm->info.channels));
        pcm->info.frames = drain(*stream, path, &pcm->samples, maximumDecodedSamples);
        if (pcm->info.frames == 0) fail(path, "has no sound in it");
        return pcm;
    }

    std::shared_ptr<const SoundPcm> makeSoundPcm(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount)
    {
        if (channels < 1 || channels > 2) throw std::invalid_argument("createSound: channels must be 1 (mono) or 2 (stereo)");
        if (sampleRate < minimumSoundRate || sampleRate > maximumSoundRate) {
            throw std::invalid_argument(std::format("createSound: the sample rate must be from {} to {} frames a second", minimumSoundRate, maximumSoundRate));
        }
        if (samples == nullptr || frameCount == 0) throw std::invalid_argument("createSound needs samples");
        if (frameCount > maximumDecodedSamples / channels) throw std::invalid_argument("createSound: too many samples");
        auto pcm = std::make_shared<SoundPcm>();
        pcm->info = {channels, sampleRate, frameCount};
        pcm->samples.assign(samples, samples + frameCount * channels);
        for (float& sample : pcm->samples) {
            if (!std::isfinite(sample)) sample = 0.0f;
        }
        return pcm;
    }

} // Lens::Internal
