#include "Sounds.hpp"

namespace Collector {

    namespace {

        Lens::SoundHandle load(Lens::Assets& assets, const std::string& assetDir, const char* file, const char* name, bool stream = false)
        {
            const std::string path = assetDir + "/sounds/" + file;
            const Lens::SoundHandle handle = assets.loadSound(path.c_str(), name, Lens::SoundOptions{.stream = stream});
            if (!handle.valid()) {
                throw Lens::Error(Lens::lastError());
            }
            return handle;
        }

    } // namespace

    Sounds Sounds::create(Lens::Assets& assets, const std::string& assetDir)
    {
        Sounds sounds;
        if (assetDir.empty()) {
            return sounds;
        }
        sounds.coin = load(assets, assetDir, "coin.ogg", "collector.coin");
        sounds.hit = load(assets, assetDir, "hit.ogg", "collector.hit");
        sounds.win = load(assets, assetDir, "win.ogg", "collector.win");
        sounds.lose = load(assets, assetDir, "lose.ogg", "collector.lose");
        sounds.crate = load(assets, assetDir, "crate.ogg", "collector.crate");
        sounds.music = load(assets, assetDir, "music.ogg", "collector.music", true); // two minutes of it: read as it plays
        return sounds;
    }

    void Sounds::play(Lens::Audio& audio, Lens::SoundHandle sound, float volume)
    {
        if (sound.valid()) {
            audio.play(sound, {.volume = volume});
        }
    }

} // Collector
