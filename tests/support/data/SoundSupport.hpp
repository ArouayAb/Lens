#pragma once

// Sound for tests: tones made of numbers, and WAV files written by hand (so no sound file has to be kept to test the loading of one).

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include "data/TestResources.hpp"

namespace LensTest {

    // A steady value: the easiest sound to measure, as everything that is heard is what the mixer did to it.
    inline std::vector<float> constantSound(uint32_t channels, uint32_t sampleRate, double seconds, float value)
    {
        return std::vector<float>(static_cast<size_t>(seconds * sampleRate) * channels, value);
    }

    inline std::vector<float> sineSound(uint32_t sampleRate, double seconds, double frequency, float amplitude)
    {
        std::vector<float> samples(static_cast<size_t>(seconds * sampleRate));
        for (size_t i = 0; i < samples.size(); ++i) {
            samples[i] = amplitude * static_cast<float>(std::sin(6.283185307179586 * frequency * static_cast<double>(i) / sampleRate));
        }
        return samples;
    }

    // Writes 16-bit PCM WAV; `declaredChannels` and `declaredRate` let a test write a file that says something else than what is in it.
    inline std::filesystem::path writeWavFile(const std::string& name, uint32_t channels, uint32_t sampleRate, const std::vector<float>& samples)
    {
        const auto path = std::filesystem::temp_directory_path() / uniqueName(name);
        std::vector<int16_t> pcm(samples.size());
        for (size_t i = 0; i < samples.size(); ++i) pcm[i] = static_cast<int16_t>(std::lround(std::max(-1.0f, std::min(1.0f, samples[i])) * 32767.0f));
        const auto dataBytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
        const auto put32 = [](std::ofstream& file, uint32_t value) { file.write(reinterpret_cast<const char*>(&value), 4); };
        const auto put16 = [](std::ofstream& file, uint16_t value) { file.write(reinterpret_cast<const char*>(&value), 2); };
        std::ofstream file(path, std::ios::binary);
        file.write("RIFF", 4);
        put32(file, 36 + dataBytes);
        file.write("WAVEfmt ", 8);
        put32(file, 16);
        put16(file, 1); // PCM
        put16(file, static_cast<uint16_t>(channels));
        put32(file, sampleRate);
        put32(file, sampleRate * channels * 2);
        put16(file, static_cast<uint16_t>(channels * 2));
        put16(file, 16);
        file.write("data", 4);
        put32(file, dataBytes);
        file.write(reinterpret_cast<const char*>(pcm.data()), dataBytes);
        return path;
    }

    inline std::vector<unsigned char> readBytes(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }

    inline std::filesystem::path writeBytes(const std::string& name, const std::vector<unsigned char>& bytes)
    {
        const auto path = std::filesystem::temp_directory_path() / uniqueName(name);
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return path;
    }

    inline const std::filesystem::path clickSound = std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg";

} // namespace LensTest
