// Tests of SoundFile: sound files read and checked, and sound made of samples.
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>
#include "engine/assets/SoundFile.hpp"
#include "data/SoundSupport.hpp"

using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // Removes the file when the test is done, whatever happens.
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() { std::error_code error; std::filesystem::remove(path, error); }
    };

} // namespace

TEST_CASE("a mono WAV file is decoded to what was written")
{
    const Cleanup file{writeWavFile("mono.wav", 1, 22050, constantSound(1, 22050, 0.5, 0.25f))};
    const auto pcm = decodeSoundFile(file.path);
    CHECK(pcm->info.channels == 1);
    CHECK(pcm->info.sampleRate == 22050);
    CHECK(pcm->info.frames == 11025);
    REQUIRE(pcm->samples.size() == 11025);
    CHECK(pcm->samples[0] == doctest::Approx(0.25f).epsilon(0.001));
    CHECK(pcm->samples[5000] == doctest::Approx(0.25f).epsilon(0.001));
    CHECK(pcm->info.seconds() == doctest::Approx(0.5));
}

TEST_CASE("a stereo WAV file keeps its two channels apart")
{
    std::vector<float> samples;
    for (int i = 0; i < 1000; ++i) {
        samples.push_back(0.5f);   // left
        samples.push_back(-0.5f);  // right
    }
    const Cleanup file{writeWavFile("stereo.wav", 2, 44100, samples)};
    const auto pcm = decodeSoundFile(file.path);
    CHECK(pcm->info.channels == 2);
    CHECK(pcm->info.frames == 1000);
    CHECK(pcm->samples[0] == doctest::Approx(0.5f).epsilon(0.001));
    CHECK(pcm->samples[1] == doctest::Approx(-0.5f).epsilon(0.001));
}

TEST_CASE("an Ogg Vorbis file is decoded, found out by what is in it and not by its name")
{
    const auto pcm = decodeSoundFile(clickSound);
    CHECK(pcm->info.channels >= 1);
    CHECK(pcm->info.sampleRate >= 8000);
    CHECK(pcm->info.frames > 100);
    CHECK(pcm->samples.size() == pcm->info.frames * pcm->info.channels);
    float loudest = 0.0f;
    for (const float sample : pcm->samples) {
        REQUIRE(std::isfinite(sample));
        loudest = std::max(loudest, std::abs(sample));
    }
    CHECK(loudest > 0.01f); // it is not silence

    const Cleanup renamed{writeBytes("really_an_ogg.wav", readBytes(clickSound))};
    CHECK(decodeSoundFile(renamed.path)->info.frames == pcm->info.frames);
}

TEST_CASE("probing a sound says what it is without keeping its samples")
{
    const auto pcm = decodeSoundFile(clickSound);
    const SoundInfo info = probeSoundFile(clickSound);
    CHECK(info.channels == pcm->info.channels);
    CHECK(info.sampleRate == pcm->info.sampleRate);
    CHECK(info.frames == pcm->info.frames);

    const Cleanup wav{writeWavFile("probe.wav", 1, 8000, constantSound(1, 8000, 1.0, 0.1f))};
    CHECK(probeSoundFile(wav.path).frames == 8000);
}

TEST_CASE("a sound stream knows what its file is and hands out a data source")
{
    const Cleanup wav{writeWavFile("stream.wav", 2, 32000, constantSound(2, 32000, 0.25, 0.1f))};
    for (const auto& path : {wav.path, clickSound}) {
        const auto stream = SoundStream::open(path);
        CHECK(stream->info().sampleRate >= 8000);
        CHECK(stream->info().channels >= 1);
        CHECK(stream->dataSource() != nullptr);
    }
}

TEST_CASE("a sound file that is missing, empty, not sound or damaged is refused with its name in the message")
{
    const auto missing = std::filesystem::temp_directory_path() / "lens_no_such_sound.ogg";
    CHECK_THROWS_WITH_AS(static_cast<void>(decodeSoundFile(missing)), doctest::Contains("lens_no_such_sound.ogg"), std::runtime_error);

    const Cleanup empty{writeBytes("empty.wav", {})};
    CHECK_THROWS_AS(static_cast<void>(decodeSoundFile(empty.path)), std::runtime_error);

    const Cleanup text{writeTempFile("words.ogg", "this is not a sound at all, it is only words")};
    CHECK_THROWS_AS(static_cast<void>(decodeSoundFile(text.path)), std::runtime_error);

    CHECK_THROWS_AS(static_cast<void>(decodeSoundFile(std::filesystem::temp_directory_path())), std::runtime_error); // a folder
    CHECK_THROWS_AS(static_cast<void>(SoundStream::open(missing)), std::runtime_error);
}

TEST_CASE("an Ogg file cut short is read as far as it goes or refused, and never ends the program")
{
    const std::vector<unsigned char> whole = readBytes(clickSound);
    REQUIRE(whole.size() > 200);
    for (const size_t keep : {size_t{0}, size_t{3}, size_t{4}, size_t{20}, size_t{60}, whole.size() / 3, whole.size() / 2, whole.size() - 1}) {
        const Cleanup cut{writeBytes("cut.ogg", std::vector<unsigned char>(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(keep)))};
        try {
            const auto pcm = decodeSoundFile(cut.path);
            CHECK(pcm->info.frames > 0); // what was there
        } catch (const std::runtime_error&) {
            CHECK(true); // refused: also fine
        }
    }
}

TEST_CASE("an Ogg file with some bytes changed is read or refused, and never ends the program")
{
    const std::vector<unsigned char> whole = readBytes(clickSound);
    for (size_t at = 0; at < whole.size(); at += whole.size() / 24 + 1) {
        std::vector<unsigned char> damaged = whole;
        damaged[at] = static_cast<unsigned char>(damaged[at] ^ 0xA5);
        const Cleanup file{writeBytes("flipped.ogg", damaged)};
        try {
            static_cast<void>(decodeSoundFile(file.path));
        } catch (const std::runtime_error&) {
            CHECK(true); // refused: also fine
        }
    }
}

TEST_CASE("a WAV file with too many channels or an odd rate is refused")
{
    const Cleanup many{writeWavFile("many.wav", 9, 44100, constantSound(9, 44100, 0.01, 0.1f))};
    CHECK_THROWS_WITH_AS(static_cast<void>(decodeSoundFile(many.path)), doctest::Contains("channels"), std::runtime_error);
    const Cleanup slow{writeWavFile("slow.wav", 1, 1000, constantSound(1, 1000, 0.1, 0.1f))};
    CHECK_THROWS_WITH_AS(static_cast<void>(decodeSoundFile(slow.path)), doctest::Contains("frames a second"), std::runtime_error);
}

TEST_CASE("a sound made of samples is checked and copied, and a sample that is not a number is silence")
{
    std::vector<float> samples = {0.5f, std::numeric_limits<float>::quiet_NaN(), -0.5f, std::numeric_limits<float>::infinity()};
    const auto pcm = makeSoundPcm(2, 44100, samples.data(), 2);
    CHECK(pcm->info.frames == 2);
    CHECK(pcm->samples == std::vector<float>{0.5f, 0.0f, -0.5f, 0.0f});

    CHECK_THROWS_AS(static_cast<void>(makeSoundPcm(0, 44100, samples.data(), 2)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(makeSoundPcm(3, 44100, samples.data(), 1)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(makeSoundPcm(1, 100, samples.data(), 2)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(makeSoundPcm(1, 44100, nullptr, 2)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(makeSoundPcm(1, 44100, samples.data(), 0)), std::invalid_argument);
}
