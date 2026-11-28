#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <lens/core/Immovable.hpp>
#include <memory>
#include <vector>

namespace Lens::Internal {

    // What a sound is: how many channels (1 mono, 2 stereo), how many frames a second, and how many frames (a frame is one sample for each channel).
    struct SoundInfo {
        uint32_t channels{0};
        uint32_t sampleRate{0};
        uint64_t frames{0};

        [[nodiscard]] double seconds() const { return sampleRate == 0 ? 0.0 : static_cast<double>(frames) / sampleRate; }
    };

    inline constexpr uint32_t maximumSoundChannels = 8;
    inline constexpr uint32_t minimumSoundRate = 8000;
    inline constexpr uint32_t maximumSoundRate = 192000;
    // What one decoded sound may take, in samples (floats): 128 MB, about 6 minutes of stereo. A longer one is streamed.
    inline constexpr uint64_t maximumDecodedSamples = uint64_t{1} << 25;

    // A sound decoded whole: interleaved floats from -1 to 1.
    struct SoundPcm {
        SoundInfo info;
        std::vector<float> samples;
    };

    // Reads a sound file: WAV, MP3, FLAC or Ogg Vorbis, found out by what the file starts with. All of these throw std::runtime_error with a message that
    // names the file for a file that is missing, damaged or not sound, and std::length_error-like runtime errors for one that is too long to decode whole.
    //
    // The decoders are miniaudio's (WAV, MP3, FLAC) and stb_vorbis (Ogg Vorbis). stb_vorbis is not written to take hostile files: a file that is damaged by accident
    // is found out, one made to attack it is not promised to be.
    [[nodiscard]] SoundInfo probeSoundFile(const std::filesystem::path& path);
    [[nodiscard]] std::shared_ptr<const SoundPcm> decodeSoundFile(const std::filesystem::path& path);

    // Sound made of samples the caller has: checks the numbers (see Assets::createSound) and copies them; a sample that is not a number becomes silence.
    [[nodiscard]] std::shared_ptr<const SoundPcm> makeSoundPcm(uint32_t channels, uint32_t sampleRate, const float* samples, size_t frameCount);

    // A sound file open for reading as it plays: each voice of a streamed sound has one of its own. The reader is what the mixer pulls frames from.
    class SoundStream final : Immovable {
    public:
        [[nodiscard]] static std::unique_ptr<SoundStream> open(const std::filesystem::path& path); // throws, like decodeSoundFile
        ~SoundStream();

        [[nodiscard]] const SoundInfo& info() const noexcept;
        // The miniaudio data source (a `ma_data_source*`), which stays valid as long as this stream. Typed as void so that only the audio code needs miniaudio.
        [[nodiscard]] void* dataSource() noexcept;

    private:
        struct State;
        explicit SoundStream(std::unique_ptr<State> state);

        std::unique_ptr<State> state_;
    };

} // Lens::Internal
