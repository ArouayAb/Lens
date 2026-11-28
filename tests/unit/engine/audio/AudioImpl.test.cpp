// Tests of AudioImpl: voices, the buses, the listener, sounds put on entities, the limit of voices. The mixer runs without a sound device here, and the tests
// read what it mixes (AudioImpl::render), so what is heard is checked as numbers.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>
#include <lens/Api.hpp>
#include "util/diagnostics/Errors.hpp"
#include "fixtures/NullWorld.hpp"
#include "data/SoundSupport.hpp"
#include "engine/audio/AudioImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    constexpr uint32_t rate = 48000;

    struct Fixture {
        World world;
        AudioImpl audio{world.scene, world.assets, false};

        // A sound that is one steady value, `seconds` long (mono unless said).
        SoundHandle steady(float value, double seconds, uint32_t channels = 1, uint32_t sampleRate = rate)
        {
            const std::vector<float> samples = constantSound(channels, sampleRate, seconds, value);
            const SoundHandle sound = world.assets.createSound(channels, sampleRate, samples.data(), samples.size() / channels);
            REQUIRE(sound.valid());
            return sound;
        }

        // What the mixer makes in the next `seconds`: left and right, one after the other for every frame.
        std::vector<float> render(double seconds)
        {
            std::vector<float> out(static_cast<size_t>(seconds * rate) * 2, 0.0f);
            const size_t frames = audio.render(out.data(), out.size() / 2);
            REQUIRE(frames == out.size() / 2);
            return out;
        }

        // The camera, as the listener's place: at `position`, turned `degrees` to the left.
        EntityId camera(const Vec3& position, float degrees = 0.0f)
        {
            const EntityId entity = world.scene.createEntity("Camera");
            world.scene.transform(entity).position = position;
            world.scene.transform(entity).rotation = Quat::angleAxis(Angle::degrees(degrees), Vec3::unitY());
            world.scene.setCamera(entity, CameraSettings{});
            world.scene.setActiveCamera(entity);
            return entity;
        }
    };

    // The average size of one channel (0 left, 1 right) over a part of the frames.
    float level(const std::vector<float>& out, int channel, size_t fromFrame, size_t toFrame)
    {
        double sum = 0.0;
        for (size_t frame = fromFrame; frame < toFrame; ++frame) sum += std::abs(out[frame * 2 + static_cast<size_t>(channel)]);
        return static_cast<float>(sum / static_cast<double>(toFrame - fromFrame));
    }

    float level(const std::vector<float>& out, int channel)
    {
        const size_t frames = out.size() / 2;
        return level(out, channel, frames / 4, frames * 3 / 4); // the middle: the start and the end may be fading
    }

} // namespace

TEST_CASE("a sound played flat is heard in both ears at its own level, then it ends")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.25f, 0.5);
    const Voice voice = fixture.audio.play(sound);
    REQUIRE(voice.valid());
    CHECK(fixture.audio.isPlaying(voice));
    CHECK(fixture.audio.playingCount() == 1);

    const auto heard = fixture.render(0.25);
    CHECK(level(heard, 0) == doctest::Approx(0.25f).epsilon(0.02));
    CHECK(level(heard, 1) == doctest::Approx(0.25f).epsilon(0.02));
    CHECK(fixture.audio.isPlaying(voice));

    fixture.render(0.3);
    CHECK_FALSE(fixture.audio.isPlaying(voice));
    CHECK(fixture.audio.playingCount() == 0);
    CHECK(level(fixture.render(0.1), 0) == 0.0f); // silence
}

TEST_CASE("the volume of a voice scales what is heard")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.4f, 1.0);
    const Voice half = fixture.audio.play(sound, {.volume = 0.5f});
    const auto heard = fixture.render(0.2);
    CHECK(level(heard, 0) == doctest::Approx(0.2f).epsilon(0.02));

    CHECK(fixture.audio.setVolume(half, 0.25f));
    CHECK(level(fixture.render(0.2), 0, 100, 5000) == doctest::Approx(0.1f).epsilon(0.05));
    CHECK(fixture.audio.setVolume(half, 0.0f));
    CHECK(level(fixture.render(0.1), 0, 200, 4000) < 0.001f);
}

TEST_CASE("a voice that is loud is limited to 4 times, and a number that is not a number is taken as 1")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.05f, 1.0);
    const Voice loud = fixture.audio.play(sound, {.volume = 1000.0f});
    CHECK(level(fixture.render(0.1), 0) == doctest::Approx(0.2f).epsilon(0.05)); // 0.05 * 4
    fixture.audio.stop(loud);
    const Voice odd = fixture.audio.play(sound, {.volume = std::nanf(""), .pitch = std::nanf("")});
    CHECK(odd.valid());
    CHECK(level(fixture.render(0.1), 0) == doctest::Approx(0.05f).epsilon(0.05));
}

TEST_CASE("a sound that loops goes on past its length and one that does not, ends")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.3f, 0.2);
    const Voice looping = fixture.audio.play(sound, {.loop = true});
    const Voice once = fixture.audio.play(sound);
    fixture.render(0.7);
    CHECK(fixture.audio.isPlaying(looping));
    CHECK_FALSE(fixture.audio.isPlaying(once));
    CHECK(level(fixture.render(0.3), 0) == doctest::Approx(0.3f).epsilon(0.02)); // no gap at the seam, on average
}

TEST_CASE("a higher pitch plays faster and ends sooner")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.3f, 1.0);
    const Voice fast = fixture.audio.play(sound, {.pitch = 2.0f});
    const Voice normal = fixture.audio.play(sound);
    const Voice slow = fixture.audio.play(sound, {.pitch = 0.5f});
    fixture.render(0.6);
    CHECK_FALSE(fixture.audio.isPlaying(fast));
    CHECK(fixture.audio.isPlaying(normal));
    CHECK(fixture.audio.isPlaying(slow));
    fixture.render(0.5);
    CHECK_FALSE(fixture.audio.isPlaying(normal));
    CHECK(fixture.audio.isPlaying(slow));
    CHECK(fixture.audio.setPitch(slow, 4.0f));
    fixture.render(0.5);
    CHECK_FALSE(fixture.audio.isPlaying(slow));
}

TEST_CASE("a sound recorded at another rate than the mixer's lasts as long as it should")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.3f, 1.0, 1, 22050);
    const Voice voice = fixture.audio.play(sound);
    fixture.render(0.95);
    CHECK(fixture.audio.isPlaying(voice));
    fixture.render(0.1);
    CHECK_FALSE(fixture.audio.isPlaying(voice));
}

TEST_CASE("a sound played at a place is heard from that side")
{
    Fixture fixture;
    fixture.camera({0, 0, 0}); // looks along -Z, so +X is to its right
    fixture.audio.update(0.016, {});
    const SoundHandle sound = fixture.steady(0.4f, 1.0);

    const Voice right = fixture.audio.playAt(sound, {5, 0, 0}, {.minDistance = 10.0f, .maxDistance = 100.0f}); // inside the full-volume distance
    const auto fromRight = fixture.render(0.2);
    CHECK(level(fromRight, 1) > level(fromRight, 0) * 3.0f);
    fixture.audio.stop(right);

    const Voice left = fixture.audio.playAt(sound, {-5, 0, 0}, {.minDistance = 10.0f, .maxDistance = 100.0f});
    const auto fromLeft = fixture.render(0.2);
    CHECK(level(fromLeft, 0) > level(fromLeft, 1) * 3.0f);
    fixture.audio.stop(left);

    const Voice ahead = fixture.audio.playAt(sound, {0, 0, -5}, {.minDistance = 10.0f, .maxDistance = 100.0f});
    const auto fromAhead = fixture.render(0.2);
    CHECK(level(fromAhead, 0) == doctest::Approx(level(fromAhead, 1)).epsilon(0.05));
    CHECK(level(fromAhead, 0) > 0.05f);
    fixture.audio.stop(ahead);
}

TEST_CASE("a sound gets quieter with the distance, as loud as it can be up to the minimum distance, and silent from the maximum")
{
    Fixture fixture;
    fixture.camera({0, 0, 0});
    fixture.audio.update(0.016, {});
    const SoundHandle sound = fixture.steady(0.4f, 3.0);
    const PlayOptions options{.minDistance = 2.0f, .maxDistance = 22.0f};

    const auto measure = [&](float distance) {
        const Voice voice = fixture.audio.playAt(sound, {0, 0, -distance}, options);
        const auto heard = fixture.render(0.1);
        fixture.audio.stop(voice);
        return level(heard, 0) + level(heard, 1);
    };
    const float near = measure(1.0f);
    const float atMinimum = measure(2.0f);
    const float middle = measure(12.0f);
    const float far = measure(22.0f);
    const float beyond = measure(60.0f);

    CHECK(near == doctest::Approx(atMinimum).epsilon(0.02));
    CHECK(middle == doctest::Approx(atMinimum * 0.5f).epsilon(0.05)); // linear: half way between 2 and 22
    CHECK(far < atMinimum * 0.02f);
    CHECK(beyond < atMinimum * 0.02f);
}

TEST_CASE("the listener follows the camera, and what a game says with setListener, until the camera is asked for again")
{
    Fixture fixture;
    const EntityId camera = fixture.camera({0, 0, 0}, -90.0f); // turned to face +X
    fixture.audio.update(0.016, {});
    const SoundHandle sound = fixture.steady(0.4f, 5.0);
    const PlayOptions options{.minDistance = 20.0f, .maxDistance = 100.0f};

    const Voice voice = fixture.audio.playAt(sound, {5, 0, 0}, options); // dead ahead of this camera
    auto heard = fixture.render(0.2);
    CHECK(level(heard, 0) == doctest::Approx(level(heard, 1)).epsilon(0.05));

    fixture.world.scene.transform(camera).rotation = Quat::identity(); // now the sound is to its right
    fixture.audio.update(0.016, {});
    heard = fixture.render(0.2);
    CHECK(level(heard, 1) > level(heard, 0) * 3.0f);

    fixture.audio.setListener({10, 0, 0}, {0, 0, -1}, {0, 1, 0}); // moved: the sound is now behind-left of 5 units to the left of it
    heard = fixture.render(0.2);
    CHECK(level(heard, 0) > level(heard, 1) * 3.0f);
    fixture.audio.update(0.016, {}); // the camera does not take it back
    heard = fixture.render(0.2);
    CHECK(level(heard, 0) > level(heard, 1) * 3.0f);

    fixture.audio.useCameraAsListener();
    fixture.audio.update(0.016, {});
    heard = fixture.render(0.2);
    CHECK(level(heard, 1) > level(heard, 0) * 3.0f);
    fixture.audio.stop(voice);
}

TEST_CASE("a listener that points nowhere is refused")
{
    Fixture fixture;
    fixture.audio.setListener({0, 0, 0}, {0, 0, 0}, {0, 1, 0});
    CHECK(Lens::lastError() != nullptr);
    fixture.audio.setListener({0, 0, 0}, {0, 0, -1}, {0, 0, 0});
    fixture.audio.setListener({std::nanf(""), 0, 0}, {0, 0, -1}, {0, 1, 0});
}

TEST_CASE("a voice at a place can be moved, and one played flat cannot")
{
    Fixture fixture;
    fixture.camera({0, 0, 0});
    fixture.audio.update(0.016, {});
    const SoundHandle sound = fixture.steady(0.4f, 2.0);
    const PlayOptions options{.minDistance = 20.0f, .maxDistance = 100.0f};
    const Voice moving = fixture.audio.playAt(sound, {-5, 0, 0}, options);
    auto heard = fixture.render(0.1);
    CHECK(level(heard, 0) > level(heard, 1) * 3.0f);
    CHECK(fixture.audio.setPosition(moving, {5, 0, 0}));
    heard = fixture.render(0.1);
    CHECK(level(heard, 1) > level(heard, 0) * 3.0f);

    const Voice flat = fixture.audio.play(sound);
    CHECK_FALSE(fixture.audio.setPosition(flat, {1, 0, 0}));
    CHECK(std::string(Lens::lastError()).find("playAt") != std::string::npos);
}

TEST_CASE("a voice that ended, or never was, is found out, and an old handle is not taken for a newer voice")
{
    Fixture fixture;
    const SoundHandle shortSound = fixture.steady(0.2f, 0.1);
    const SoundHandle longSound = fixture.steady(0.2f, 5.0);

    const Voice first = fixture.audio.play(shortSound);
    fixture.render(0.2);
    CHECK_FALSE(fixture.audio.isPlaying(first));
    CHECK_FALSE(fixture.audio.stop(first));
    CHECK_FALSE(fixture.audio.setVolume(first, 0.5f));
    CHECK_FALSE(fixture.audio.setPitch(first, 2.0f));
    CHECK_FALSE(fixture.audio.setPosition(first, {}));
    CHECK(std::string(Lens::lastError()).find("ended") != std::string::npos);

    const Voice second = fixture.audio.play(longSound); // the place of the first is used again
    CHECK(second != first);
    CHECK(fixture.audio.isPlaying(second));
    CHECK_FALSE(fixture.audio.isPlaying(first));
    CHECK_FALSE(fixture.audio.stop(first));
    CHECK(fixture.audio.isPlaying(second)); // the old handle did not stop the new voice

    CHECK_FALSE(fixture.audio.isPlaying(Voice{}));
    CHECK_FALSE(fixture.audio.stop(Voice{}));
    CHECK_FALSE(fixture.audio.isPlaying(Voice{9999, 1}));
    CHECK_FALSE(fixture.audio.stop(Voice{9999, 1}));
}

TEST_CASE("a sound that is not there is not played, and the error says so")
{
    Fixture fixture;
    CHECK_FALSE(fixture.audio.play(SoundHandle{}).valid());
    CHECK(std::string(Lens::lastError()).find("sound") != std::string::npos);
    const SoundHandle sound = fixture.steady(0.2f, 0.1);
    CHECK(fixture.world.assets.release(sound));
    CHECK_FALSE(fixture.audio.play(sound).valid());
    CHECK_FALSE(fixture.audio.playAt(sound, {}).valid());
    CHECK_FALSE(fixture.audio.playMusic(sound).valid());
    CHECK(fixture.audio.playingCount() == 0);
}

TEST_CASE("a sound that is released while it plays goes on to its end")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.3f, 0.4);
    const Voice voice = fixture.audio.play(sound);
    REQUIRE(fixture.world.assets.release(sound));
    const auto heard = fixture.render(0.2);
    CHECK(level(heard, 0) == doctest::Approx(0.3f).epsilon(0.02));
    CHECK(fixture.audio.isPlaying(voice));
    fixture.render(0.3);
    CHECK_FALSE(fixture.audio.isPlaying(voice));
}

TEST_CASE("a stopped voice is silent at once, and one stopped with a fade fades out and then goes")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.4f, 5.0);
    const Voice now = fixture.audio.play(sound);
    REQUIRE(fixture.audio.stop(now));
    CHECK_FALSE(fixture.audio.isPlaying(now));
    CHECK(fixture.audio.playingCount() == 0);
    CHECK(level(fixture.render(0.05), 0) == 0.0f);

    const Voice fading = fixture.audio.play(sound);
    REQUIRE(fixture.audio.stop(fading, 0.4f));
    CHECK_FALSE(fixture.audio.isPlaying(fading)); // it was told to stop
    CHECK(fixture.audio.playingCount() == 1);     // and is still there, fading
    const auto start = fixture.render(0.1);
    const auto end = fixture.render(0.3);
    CHECK(level(start, 0, 0, start.size() / 2) > level(end, 0, end.size() / 2 - 2000, end.size() / 2));
    fixture.render(0.1);
    CHECK(fixture.audio.playingCount() == 0);
}

TEST_CASE("the music loops on the music bus, and a new music fades over the old one")
{
    Fixture fixture;
    const SoundHandle first = fixture.steady(0.3f, 0.5);
    const SoundHandle second = fixture.steady(0.1f, 0.5);
    CHECK_FALSE(fixture.audio.music().valid());

    const Voice a = fixture.audio.playMusic(first, {.fadeSeconds = 0.0f});
    REQUIRE(a.valid());
    CHECK(fixture.audio.music() == a);
    fixture.render(1.2); // longer than the sound: it loops
    CHECK(fixture.audio.isPlaying(a));

    const Voice b = fixture.audio.playMusic(second, {.fadeSeconds = 0.5f});
    CHECK(fixture.audio.music() == b);
    CHECK_FALSE(fixture.audio.isPlaying(a)); // the old one is fading out
    CHECK(fixture.audio.playingCount() == 2);
    fixture.render(0.7);
    CHECK(fixture.audio.playingCount() == 1);
    const auto heard = fixture.render(0.2);
    CHECK(level(heard, 0) == doctest::Approx(0.1f).epsilon(0.03));

    fixture.audio.stopMusic();
    CHECK_FALSE(fixture.audio.music().valid());
    CHECK(fixture.audio.playingCount() == 0);
}

TEST_CASE("the settings scale the buses and the master, and muting silences everything")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.4f, 5.0);
    fixture.audio.play(sound);
    fixture.audio.play(sound, {.bus = AudioBus::Music});

    AudioSettings settings;
    fixture.audio.update(0.0, settings);
    CHECK(level(fixture.render(0.1), 0) == doctest::Approx(0.8f).epsilon(0.03)); // both voices

    settings.music = 0.0f;
    fixture.audio.update(0.0, settings);
    CHECK(level(fixture.render(0.1), 0, 500, 4000) == doctest::Approx(0.4f).epsilon(0.03)); // the effects only

    settings.music = 1.0f;
    settings.effects = 0.5f;
    settings.master = 0.5f;
    fixture.audio.update(0.0, settings);
    CHECK(level(fixture.render(0.1), 0, 500, 4000) == doctest::Approx((0.4f * 0.5f + 0.4f) * 0.5f).epsilon(0.03));

    settings.muted = true;
    fixture.audio.update(0.0, settings);
    CHECK(level(fixture.render(0.1), 0, 500, 4000) < 0.001f);
    settings.muted = false;
    fixture.audio.update(0.0, settings);
    CHECK(level(fixture.render(0.1), 0, 500, 4000) > 0.1f); // the volumes were kept
}

TEST_CASE("at most 64 voices play, the quietest one that does not loop makes room, and a full house of loops refuses a new voice")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.01f, 30.0);
    std::vector<Voice> voices;
    for (int i = 0; i < 64; ++i) voices.push_back(fixture.audio.play(sound, {.volume = 0.5f + 0.01f * static_cast<float>(i)}));
    for (const Voice& voice : voices) REQUIRE(voice.valid());
    CHECK(fixture.audio.playingCount() == 64);

    const Voice extra = fixture.audio.play(sound, {.volume = 2.0f});
    CHECK(extra.valid());
    CHECK(fixture.audio.playingCount() == 64);
    CHECK_FALSE(fixture.audio.isPlaying(voices[0])); // the quietest
    CHECK(fixture.audio.isPlaying(voices[1]));
    CHECK(fixture.audio.isPlaying(extra));

    fixture.audio.stopAll();
    CHECK(fixture.audio.playingCount() == 0);
    for (int i = 0; i < 64; ++i) REQUIRE(fixture.audio.play(sound, {.loop = true}).valid());
    CHECK_FALSE(fixture.audio.play(sound).valid());
    CHECK(std::string(Lens::lastError()).find("loops") != std::string::npos);
    CHECK(fixture.audio.playingCount() == 64);
}

TEST_CASE("far voices are the first to give up their place")
{
    Fixture fixture;
    fixture.camera({0, 0, 0});
    fixture.audio.update(0.016, {});
    const SoundHandle sound = fixture.steady(0.01f, 30.0);
    std::vector<Voice> voices;
    for (int i = 0; i < 64; ++i) voices.push_back(fixture.audio.playAt(sound, {0, 0, -1.0f - static_cast<float>(i)}, {.minDistance = 1.0f, .maxDistance = 100.0f}));
    const Voice near = fixture.audio.play(sound);
    REQUIRE(near.valid());
    CHECK_FALSE(fixture.audio.isPlaying(voices[63])); // the farthest
    CHECK(fixture.audio.isPlaying(voices[0]));
}

TEST_CASE("a streamed sound plays from its file, loops, and each voice has its own place in it")
{
    Fixture fixture;
    const auto path = writeWavFile("streamed.wav", 1, 32000, constantSound(1, 32000, 0.5, 0.25f));
    const SoundHandle sound = fixture.world.assets.loadSound(path.string().c_str(), SoundOptions{.stream = true});
    REQUIRE(sound.valid());
    CHECK(fixture.world.assets.soundDuration(sound) == doctest::Approx(0.5f));

    const Voice early = fixture.audio.play(sound);
    fixture.render(0.3);
    const Voice late = fixture.audio.play(sound); // starts from the beginning though the first is 0.3 s in
    fixture.render(0.3);
    CHECK_FALSE(fixture.audio.isPlaying(early)); // 0.6 s: over
    CHECK(fixture.audio.isPlaying(late));        // 0.3 s: not yet
    CHECK(level(fixture.render(0.1), 0, 0, 4800) == doctest::Approx(0.25f).epsilon(0.03));

    const Voice looping = fixture.audio.play(sound, {.loop = true});
    fixture.render(1.3);
    CHECK(fixture.audio.isPlaying(looping));
    std::filesystem::remove(path);
}

TEST_CASE("an Ogg Vorbis sound plays, from memory and streamed")
{
    Fixture fixture;
    const std::string file = clickSound.string();
    const SoundHandle inMemory = fixture.world.assets.loadSound(file.c_str());
    const SoundHandle streamed = fixture.world.assets.loadSound(file.c_str(), SoundOptions{.stream = true});
    REQUIRE(inMemory.valid());
    REQUIRE(streamed.valid());
    CHECK(inMemory != streamed);
    CHECK(fixture.world.assets.soundDuration(inMemory) == doctest::Approx(fixture.world.assets.soundDuration(streamed)).epsilon(0.01));

    const Voice a = fixture.audio.play(inMemory);
    const Voice b = fixture.audio.play(streamed);
    const auto heard = fixture.render(0.02);
    float loudest = 0.0f;
    for (const float sample : heard) loudest = std::max(loudest, std::abs(sample));
    CHECK(loudest > 0.01f);
    fixture.render(static_cast<double>(fixture.world.assets.soundDuration(inMemory)) + 0.1);
    CHECK_FALSE(fixture.audio.isPlaying(a));
    CHECK_FALSE(fixture.audio.isPlaying(b));
}

TEST_CASE("without a sound device the mixer is the same, nothing is heard, and the frames take the voices' time")
{
    Fixture fixture;
    CHECK_FALSE(fixture.audio.hasOutput());
    CHECK(fixture.audio.sampleRate() == rate);
    const SoundHandle sound = fixture.steady(0.3f, 0.5);
    const Voice voice = fixture.audio.play(sound);
    fixture.audio.update(0.2, {});
    CHECK(fixture.audio.isPlaying(voice));
    fixture.audio.update(0.2, {});
    CHECK(fixture.audio.isPlaying(voice));
    fixture.audio.update(0.2, {});
    CHECK_FALSE(fixture.audio.isPlaying(voice)); // 0.6 s went by

    const Voice another = fixture.audio.play(sound);
    fixture.audio.update(100.0, {}); // a frame that took very long: no more than a quarter of a second of it is mixed, so the sound ends over a few
    fixture.audio.update(100.0, {});
    fixture.audio.update(100.0, {});
    CHECK_FALSE(fixture.audio.isPlaying(another));
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 0);
}

// --- AudioSource: sound on entities ---------------------------------------------------------------------------

namespace {

    AudioSource looping(SoundHandle sound)
    {
        AudioSource source;
        source.sound = sound;
        source.loop = true;
        source.minDistance = 20.0f;
        source.maxDistance = 100.0f;
        return source;
    }

} // namespace

TEST_CASE("an entity with an audio source plays from the frame it is seen, from where it is")
{
    Fixture fixture;
    fixture.camera({0, 0, 0});
    const SoundHandle sound = fixture.steady(0.4f, 1.0);
    const EntityId lamp = fixture.world.scene.createEntity("Lamp");
    fixture.world.scene.transform(lamp).position = {-5, 0, 0};
    fixture.world.scene.setAudioSource(lamp, looping(sound));
    CHECK_FALSE(fixture.audio.isSourcePlaying(lamp)); // not seen yet
    CHECK(fixture.audio.playingCount() == 0);

    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.isSourcePlaying(lamp));
    CHECK(fixture.audio.playingCount() == 1);
    auto heard = fixture.render(0.1);
    CHECK(level(heard, 0) > level(heard, 1) * 3.0f);

    fixture.world.scene.transform(lamp).position = {5, 0, 0}; // it moves, and the sound with it
    fixture.audio.update(0.0, {});
    heard = fixture.render(0.1);
    CHECK(level(heard, 1) > level(heard, 0) * 3.0f);
    CHECK(fixture.audio.playingCount() == 1); // one voice, not a new one a frame
}

TEST_CASE("an audio source follows its parent through the hierarchy")
{
    Fixture fixture;
    fixture.camera({0, 0, 0});
    const SoundHandle sound = fixture.steady(0.4f, 1.0);
    const EntityId carrier = fixture.world.scene.createEntity("Carrier");
    const EntityId lamp = fixture.world.scene.createEntity("Lamp");
    REQUIRE(fixture.world.scene.setParent(lamp, carrier, false));
    fixture.world.scene.transform(lamp).position = {1, 0, 0};
    fixture.world.scene.setAudioSource(lamp, looping(sound));

    fixture.world.scene.transform(carrier).position = {-10, 0, 0}; // the lamp is at -9
    fixture.audio.update(0.0, {});
    auto heard = fixture.render(0.1);
    CHECK(level(heard, 0) > level(heard, 1) * 3.0f);

    fixture.world.scene.transform(carrier).position = {10, 0, 0}; // at 11
    fixture.audio.update(0.0, {});
    heard = fixture.render(0.1);
    CHECK(level(heard, 1) > level(heard, 0) * 3.0f);
}

TEST_CASE("a source that does not play on start waits for playSource, and playSource starts it again from the beginning")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.4f, 0.5);
    const EntityId entity = fixture.world.scene.createEntity("Bell");
    AudioSource source;
    source.sound = sound;
    source.playOnStart = false;
    source.spatial = false;
    fixture.world.scene.setAudioSource(entity, source);
    fixture.audio.update(0.0, {});
    CHECK_FALSE(fixture.audio.isSourcePlaying(entity));

    REQUIRE(fixture.audio.playSource(entity));
    CHECK(fixture.audio.isSourcePlaying(entity));
    fixture.render(0.4);
    REQUIRE(fixture.audio.playSource(entity)); // from the beginning, though it is playing
    fixture.render(0.4);
    CHECK(fixture.audio.isSourcePlaying(entity));
    fixture.render(0.2);
    CHECK_FALSE(fixture.audio.isSourcePlaying(entity)); // it ended
    fixture.audio.update(0.0, {});
    CHECK_FALSE(fixture.audio.isSourcePlaying(entity)); // and is not started again by itself

    REQUIRE(fixture.audio.playSource(entity));
    REQUIRE(fixture.audio.stopSource(entity));
    CHECK_FALSE(fixture.audio.isSourcePlaying(entity));
    CHECK(fixture.audio.playingCount() == 0);
}

TEST_CASE("an audio source stops when its entity or its part goes away")
{
    Fixture fixture;
    const SoundHandle sound = fixture.steady(0.4f, 1.0);
    const EntityId first = fixture.world.scene.createEntity("First");
    const EntityId second = fixture.world.scene.createEntity("Second");
    fixture.world.scene.setAudioSource(first, looping(sound));
    fixture.world.scene.setAudioSource(second, looping(sound));
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 2);

    fixture.world.scene.destroy(first);
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 1);
    CHECK_FALSE(fixture.audio.isSourcePlaying(first));

    REQUIRE(fixture.world.scene.remove<AudioSource>(second));
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 0);
}

TEST_CASE("changing an audio source changes what is heard, and another sound starts it again")
{
    Fixture fixture;
    const SoundHandle loud = fixture.steady(0.4f, 5.0);
    const SoundHandle quiet = fixture.steady(0.1f, 5.0);
    const EntityId entity = fixture.world.scene.createEntity("Thing");
    AudioSource source;
    source.sound = loud;
    source.loop = true;
    source.spatial = false;
    fixture.world.scene.setAudioSource(entity, source);
    fixture.audio.update(0.0, {});
    CHECK(level(fixture.render(0.1), 0) == doctest::Approx(0.4f).epsilon(0.03));

    source.volume = 0.5f;
    fixture.world.scene.setAudioSource(entity, source);
    fixture.audio.update(0.0, {});
    CHECK(level(fixture.render(0.1), 0, 500, 4000) == doctest::Approx(0.2f).epsilon(0.03));

    source.sound = quiet;
    fixture.world.scene.setAudioSource(entity, source);
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 1);
    CHECK(level(fixture.render(0.1), 0, 500, 4000) == doctest::Approx(0.05f).epsilon(0.05));

    source.pitch = 2.0f;
    source.loop = false;
    fixture.world.scene.setAudioSource(entity, source);
    fixture.audio.update(0.0, {});
    fixture.render(3.0); // 5 s of sound at twice the speed: 2.5 s
    CHECK_FALSE(fixture.audio.isSourcePlaying(entity));
}

TEST_CASE("a source without a sound, with a sound that is gone, or on an entity that has none, plays nothing and says why")
{
    Fixture fixture;
    const EntityId empty = fixture.world.scene.createEntity("Empty");
    fixture.world.scene.setAudioSource(empty, AudioSource{});
    fixture.audio.update(0.0, {});
    CHECK(fixture.audio.playingCount() == 0);
    CHECK_FALSE(fixture.audio.playSource(empty));
    CHECK(std::string(Lens::lastError()).find("sound") != std::string::npos);

    const EntityId plain = fixture.world.scene.createEntity("Plain");
    CHECK_FALSE(fixture.audio.playSource(plain));
    CHECK(std::string(Lens::lastError()).find("AudioSource") != std::string::npos);
    CHECK_FALSE(fixture.audio.stopSource(plain));
    CHECK_FALSE(fixture.audio.isSourcePlaying(plain));
    CHECK_FALSE(fixture.audio.playSource(NullEntityId));
}
