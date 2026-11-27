# 10. Audio

Sound in Lens is three things:

* a **sound**: an asset (samples in memory, or a file read as it plays);
* a **voice**: one sound playing now, which you can change or stop;
* an **`AudioSource`**: a part that makes an entity sound, from where it is.

The audio library (miniaudio, with stb_vorbis for Ogg Vorbis) is compiled into Lens and none of it shows in the public headers (`lens/Audio.hpp`). The API is `engine->audio()`; sounds are loaded
with `engine->assets()`. An entity has no `audio()` shortcut: play sounds from your `Game`, or give entities the `Audio&` they need (or use an `AudioSource` part, which needs no code).

```cpp
Lens::SoundHandle coin = engine->assets().loadSound("sounds/coin.ogg");
engine->audio().play(coin);                                         // flat: the same in both ears (a menu, a pickup, a jingle)
engine->audio().playAt(boom, {10, 0, 3}, {.maxDistance = 80});      // in the world: quieter with distance, from the left or right
engine->audio().playMusic(theme, {.fadeSeconds = 2});               // loops, and fades over the music that was playing
```

## Sounds

`Assets::loadSound(path, name, options)` reads **WAV, MP3, FLAC or Ogg Vorbis** (found out from what is in the file, not from its name). Like other assets, a sound is shared by file, can be
named (`findSound`), is released with `release`, and a released or foreign handle is detected.

```cpp
Lens::SoundHandle click = assets.loadSound("click.ogg", "click");                       // in memory (the default): decoded whole when loaded; for effects
Lens::SoundHandle theme = assets.loadSound("theme.ogg", Lens::SoundOptions{.stream = true});   // streamed: read from the file as it plays; for music
float seconds = assets.soundDuration(click);
assets.release(click);
```

* **In memory (default):** the file is decoded whole to floats when loaded, so playing costs nothing more. A sound may take 128 MB decoded (about 6 minutes of stereo); a longer one is refused with
  a message that says to stream it.
* **Streamed (`.stream = true`):** only the file is checked at load time; each voice opens the file and reads from it as it plays, each with its own place in it. For music. **The file must stay where
  it is while voices play it.**
* **From samples:** `createSound(channels, sampleRate, samples, frameCount)`: 1 or 2 channels of interleaved floats from -1 to 1, for sound your game makes itself. A sample that is not a number
  becomes silence.

```cpp
// A half-second 440 Hz beep.
std::vector<float> samples(22050);
for (size_t i = 0; i < samples.size(); ++i) samples[i] = 0.3f * std::sin(2.0f * Lens::pi * 440.0f * static_cast<float>(i) / 44100.0f);
Lens::SoundHandle beep = assets.createSound(1, 44100, samples.data(), samples.size());
```

Releasing a sound that is playing does not cut it off: the voice holds the samples (or its own file) and plays to the end.

## Voices

`play` and `playAt` return a **`Voice`**: a handle with a generation, like assets'. Once the sound ends, the voice is gone; a stale handle is detected (`isPlaying` says no, and `stop` and the
setters return false) and is never taken for a newer voice.

| Call | What it does |
|---|---|
| `play(sound, {volume, pitch, loop, bus})` | from the beginning, in both ears equally |
| `playAt(sound, position, {..., minDistance, maxDistance})` | from a place in the world |
| `stop(voice, fadeSeconds)` | at once, or fading out over that time |
| `isPlaying(voice)` | false once it has ended or was stopped |
| `setVolume`, `setPitch`, `setPosition` | while it plays. `setPosition` is for `playAt` voices only |
| `playMusic(sound, {volume, loop, fadeSeconds})`, `stopMusic(fade)`, `music()` | **one** music at a time: a new one fades in while the old one fades out |
| `stopAll()`, `playingCount()` | |

`PlayOptions`: `volume` 0 to 4 (1 is as the sound was made), `pitch` 0.1 to 4 (2 is an octave up and twice as fast), `loop`, `bus`, `minDistance` (1), `maxDistance` (50).
Numbers that are not numbers are taken as 1. `MusicOptions`: `volume`, `loop` (default **true**), `fadeSeconds` (default 1).

```cpp
Lens::Voice engine_hum = audio.play(hum, {.volume = 0.6f, .loop = true});
audio.setPitch(engine_hum, 1.0f + speed * 0.1f);      // change it while it plays
audio.stop(engine_hum, 0.5f);                          // fade out over half a second
```

**At most 64 voices play at once.** A new voice over the limit takes the place of one that is fading out, or else of the quietest one that does not loop (quietest as the listener hears it);
if every voice loops, the new one is not played and `lastError()` says so.

## Where sound comes from, and where it is heard

`playAt` voices have a place. The **listener** is the **active camera** of the scene (place and direction, read every frame), or what you set with `setListener(position, forward, up)` until you call
`useCameraAsListener()`.

* **Distance:** as loud as it can be up to `minDistance` (1 by default), fading in a straight line to silence at `maxDistance` (50). It is a game's usual choice and easy to tune; not how sound
  fades in air.
* **Direction:** from the left or right of the listener, by where the voice is. A voice straight ahead or behind is in the middle (stereo has no front/back cue).
* There is **no** Doppler effect, no echo and no blocking by walls.

Coordinates are the engine's (right-handed, Y up, a camera looks down -Z).

## AudioSource: sound on an entity

```cpp
engine->scene().create("Lamp").setAudioSource({.sound = hum, .loop = true, .maxDistance = 20});
```

or in a scene file (sounds first, then the entities that name them):

```json
{
  "sounds":   [ { "name": "hum", "file": "hum.ogg" }, { "name": "theme", "file": "theme.ogg", "stream": true } ],
  "entities": [ { "name": "Lamp", "audioSource": { "sound": "hum", "loop": true, "maxDistance": 20 } } ]
}
```

> **Known problem in 0.2.0:** in a scene file, an entity entry that has both `"type"` and `"audioSource"` fails to load. Give the sound its own entity (a child, with `"parent"`), or use `setAudioSource` from code.

`AudioSource` fields: `sound`, `volume`, `pitch`, `loop`, `playOnStart` (true), `spatial` (true), `bus` (`"effects"` or `"music"`), `minDistance`, `maxDistance`.

The engine looks at the `AudioSource` parts every frame:

* the first frame it sees a part, it **starts** it, if `playOnStart` and the part has a sound;
* every frame it follows the entity's **world** place (a lamp that is a child of a moving thing carries its sound along) and applies changes of volume, pitch, loop and distances; another sound, bus or
  `spatial` starts it again;
* a part that ended on its own (not looping) is **not** started again by itself: `audio.playSource(entity)` starts it from the beginning, `stopSource(entity)` stops it, `isSourcePlaying(entity)` asks;
* when the entity or the part goes away, its voice stops.

`spatial = false` plays it flat from wherever the entity is: music or a menu sound.

## Buses and volumes

Every voice goes through one of two **buses**, `AudioBus::Effects` or `AudioBus::Music`, each with its own volume in the settings, for the sliders of an options menu. A voice is on Effects unless
played with `.bus = AudioBus::Music` (`playMusic` always uses Music).

```cpp
Lens::EngineSettings settings = engine->settings();
settings.audio.master = 0.5f;    // 0 to 1
settings.audio.music = 0.8f;     // the Music bus
settings.audio.effects = 1.0f;   // the Effects bus
settings.audio.muted = true;     // silences everything and keeps the volumes
engine->applySettings(settings);
```

What is heard is **the voice's volume × its bus's × the master**. The settings file has an `audio` section with the same names; settings are applied once a frame.

## Without a sound device

`EngineConfig::audio.output` is `Auto` (a device, except in a headless engine: nothing to hear), `Device` or `None`. A device that cannot be opened (no sound card, a server) is **not an error**: the engine
writes a line to the log and goes on without one; `audio().hasOutput()` says which it is. Without a device the sound still "plays": voices start, take their time and end as they would, so code that
waits for a sound to finish works the same everywhere, and tests can check `isPlaying` and `playingCount`.

## Threads

With a device, the audio library mixes on a thread of its own. That thread only reads numbers (volume, place, ...) that Lens sets from the engine thread and **never calls your code**. Everything you call
comes from the engine thread, as always.

## Not done yet

Effects (reverb, filters, echo), blocking by walls (muffled sound behind a wall), Doppler, recording from a microphone, a mixer graph of your own, surround sound, and sample-accurate scheduling.

Treat sound files as part of your game, not as input from strangers: the Ogg Vorbis decoder defends against damage by accident, not against files made to attack it.
