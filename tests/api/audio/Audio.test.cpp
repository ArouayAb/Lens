// Tests of the public API for sound: loading and making sounds, playing them, the settings, and sounds on entities. Written as a user of Lens would write them:
// public headers and the shared library only. A headless engine has no sound device, so nothing is heard; what voices do is what is checked.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <lens/lens.hpp>
#include <string>
#include <thread>
#include <vector>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    SoundHandle beep(Engine& engine, double seconds, const char* name = nullptr)
    {
        const std::vector<float> samples(static_cast<size_t>(seconds * 48000.0), 0.3f);
        return engine.assets().createSound(1, 48000, samples.data(), samples.size(), name);
    }

    // Frames, a little apart (the frames take real time), until `done` or two seconds have passed.
    template<typename Done>
    bool framesUntil(Engine& engine, Done done)
    {
        const auto start = std::chrono::steady_clock::now();
        while (std::chrono::steady_clock::now() - start < std::chrono::seconds(2)) {
            if (!engine.beginFrame()) return false;
            engine.endFrame();
            if (done()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    }

} // namespace

TEST_CASE("a headless engine has no sound device, and its sounds still take their time")
{
    auto engine = makeNullEngine();
    CHECK_FALSE(engine->audio().hasOutput());
    const Voice voice = engine->audio().play(beep(*engine, 0.05));
    REQUIRE(voice.valid());
    CHECK(engine->audio().isPlaying(voice));
    CHECK(engine->audio().playingCount() == 1);
    CHECK(framesUntil(*engine, [&] { return !engine->audio().isPlaying(voice); }));
    CHECK(engine->audio().playingCount() == 0);
}

TEST_CASE("an engine can be asked for no sound device, and for a device it may not get")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.audio.output = AudioOutput::None;
    CHECK_FALSE(Engine::create(config)->audio().hasOutput());
    config.audio.output = AudioOutput::Device; // a machine without a sound card goes on silently; one with it plays
    CHECK_NOTHROW(static_cast<void>(Engine::create(config)->audio().playingCount()));
}

TEST_CASE("sounds are loaded from files of each format the engine reads, by name, and released")
{
    auto engine = makeNullEngine();
    Assets& assets = engine->assets();
    const std::string ogg = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").string();
    const SoundHandle click = assets.loadSound(ogg.c_str(), "click");
    REQUIRE(click.valid());
    CHECK(assets.findSound("click") == click);
    CHECK(assets.soundDuration(click) > 0.0f);
    CHECK(assets.release(click));
    CHECK_FALSE(assets.release(click));
    CHECK_FALSE(assets.findSound("click").valid());

    CHECK_FALSE(assets.loadSound("no_such_sound.wav").valid());
    CHECK(std::string(lastError()).find("no_such_sound.wav") != std::string::npos);
}

TEST_CASE("a sound that is played fails with a message when the sound is not there, and with the limit when voices run out")
{
    auto engine = makeNullEngine();
    Audio& audio = engine->audio();
    CHECK_FALSE(audio.play(SoundHandle{}).valid());
    CHECK(std::string(lastError()).find("sound") != std::string::npos);

    const SoundHandle long_ = beep(*engine, 10.0);
    for (int i = 0; i < 64; ++i) REQUIRE(audio.play(long_, {.loop = true}).valid());
    CHECK_FALSE(audio.play(long_).valid());
    CHECK(std::string(lastError()).find("loops") != std::string::npos);
    audio.stopAll();
    CHECK(audio.playingCount() == 0);
}

TEST_CASE("voices can be changed and stopped, and a handle to an ended voice is found out")
{
    auto engine = makeNullEngine();
    Audio& audio = engine->audio();
    const SoundHandle sound = beep(*engine, 10.0);
    const Voice flat = audio.play(sound, {.volume = 0.5f, .pitch = 1.2f});
    const Voice placed = audio.playAt(sound, {1, 2, 3}, {.maxDistance = 20.0f});
    CHECK(audio.setVolume(flat, 0.2f));
    CHECK(audio.setPitch(flat, 0.8f));
    CHECK(audio.setPosition(placed, {4, 5, 6}));
    CHECK_FALSE(audio.setPosition(flat, {4, 5, 6})); // played flat: it has no place
    CHECK(audio.stop(flat));
    CHECK_FALSE(audio.isPlaying(flat));
    CHECK_FALSE(audio.stop(flat));
    CHECK_FALSE(audio.setVolume(flat, 1.0f));
    CHECK(audio.isPlaying(placed));
    CHECK(audio.stop(placed, 0.5f));
    CHECK_FALSE(audio.isPlaying(placed)); // it is fading out
}

TEST_CASE("the music loops, there is one at a time, and it can be stopped")
{
    auto engine = makeNullEngine();
    Audio& audio = engine->audio();
    const Voice first = audio.playMusic(beep(*engine, 0.05));
    REQUIRE(first.valid());
    CHECK(audio.music() == first);
    CHECK(framesUntil(*engine, [] { return false; }) == false); // two seconds of frames: it is still there, looping
    CHECK(audio.isPlaying(first));

    const Voice second = audio.playMusic(beep(*engine, 0.05), {.fadeSeconds = 0.0f});
    CHECK(audio.music() == second);
    CHECK_FALSE(audio.isPlaying(first));
    audio.stopMusic();
    CHECK_FALSE(audio.music().valid());
    CHECK(audio.playingCount() == 0);
}

TEST_CASE("the audio settings are limited, applied, and saved in the settings file")
{
    const auto path = std::filesystem::temp_directory_path() / uniqueName("lens_api_audio_settings.json");
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    const std::string pathText = path.string();
    config.settingsFile = pathText.c_str();
    {
        auto engine = Engine::create(config);
        EngineSettings settings = engine->settings();
        CHECK(settings.audio.master == 1.0f);
        settings.audio.master = 0.5f;
        settings.audio.music = 7.0f; // too loud: limited
        settings.audio.muted = true;
        CHECK(engine->applySettings(settings).adjusted);
        CHECK(engine->settings().audio.music == 1.0f);
        CHECK(engine->settings().audio.master == 0.5f);
        CHECK(engine->saveSettings());
    }
    {
        auto engine = Engine::create(config);
        CHECK(engine->settings().audio.master == doctest::Approx(0.5f));
        CHECK(engine->settings().audio.muted);
    }
    std::filesystem::remove(path);
}

TEST_CASE("an audio source is a part like the others, and plays from its entity")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const SoundHandle sound = beep(*engine, 10.0);

    const EntityId lamp = scene.create("Lamp");
    CHECK_FALSE(scene.hasAudioSource(lamp));
    AudioSource source;
    source.sound = sound;
    source.loop = true;
    scene.setAudioSource(lamp, source);
    REQUIRE(scene.hasAudioSource(lamp));
    CHECK(scene.audioSource(lamp) == source);
    CHECK(scene.component<AudioSource>(lamp) != nullptr);

    CHECK_FALSE(engine->audio().isSourcePlaying(lamp)); // the engine has not had a frame to see it
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->audio().isSourcePlaying(lamp));

    CHECK(engine->audio().stopSource(lamp));
    CHECK_FALSE(engine->audio().isSourcePlaying(lamp));
    CHECK(engine->audio().playSource(lamp));
    scene.destroy(lamp);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->audio().playingCount() == 0);

    CHECK_FALSE(engine->audio().playSource(lamp)); // gone
    const EntityId bare = scene.create("Bare");
    CHECK_FALSE(engine->audio().playSource(bare));
    CHECK(scene.create("Chained").setAudioSource(source).entity() != NullEntityId);
}

TEST_CASE("a scene file with sounds and audio sources builds them")
{
    auto engine = makeNullEngine();
    const std::string click = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").generic_string();
    const auto path = writeScene("lens_api_audio_scene.json", R"({ "sounds": [ { "name": "click", "file": ")" + click + R"(" } ],
        "entities": [ { "name": "Bell", "audioSource": { "sound": "click", "loop": true } } ] })");
    REQUIRE(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    const EntityId bell = engine->scene().find("Bell");
    REQUIRE(engine->scene().hasAudioSource(bell));
    CHECK(engine->scene().audioSource(bell).loop);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(engine->audio().isSourcePlaying(bell));

    const auto broken = writeScene("lens_api_audio_broken.json", R"({ "entities": [ { "name": "Bad", "audioSource": { "sound": "nothing" } } ] })");
    CHECK(engine->scene().loadFile(broken.string().c_str()) == -1);
    CHECK(std::string(lastError()).find("nothing") != std::string::npos);
    std::filesystem::remove(broken);
}
