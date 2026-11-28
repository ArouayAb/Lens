# Audio

Sound in Lens is three things: a **sound** (an asset: samples in memory, or a file to read as it plays), a **voice** (one sound playing now, which you can change or stop), and an
**`AudioSource`** (a part that makes an entity sound). The library behind it is miniaudio (one header, compiled into Lens; Ogg Vorbis is read by stb_vorbis); none of it shows in the
public headers (`include/lens/audio/Audio.hpp`).

```cpp
Lens::SoundHandle coin = engine->assets().loadSound("coin.ogg");
engine->audio().play(coin);                                         // flat: the same in both ears (a menu, a pickup, a jingle)
engine->audio().playAt(boom, {10, 0, 3}, {.maxDistance = 80});      // in the world: quieter with distance, from the left or right
engine->audio().playMusic(theme, {.fadeSeconds = 2});               // loops, and fades over the music that was playing
```

## Sounds

`Assets::loadSound(path, name, options)` reads WAV, MP3, FLAC or Ogg Vorbis (found out from what is in the file, not from its name). Like the other assets, a sound is shared by file (loading
the same file the same way gives the same handle and one more reference), can be named (`findSound`), is released with `release`, and a released or foreign handle is found out.

* **In memory (the default):** the file is decoded whole to floats when it is loaded, so playing costs nothing more. For effects. A sound may take 128 MB decoded (about 6 minutes of stereo);
  a longer one is refused with a message that says to stream it.
* **Streamed (`SoundOptions{.stream = true}`):** only the file is checked when it is loaded; each voice opens the file and reads from it as it plays. For music. Every voice has its own place in
  the file. The file must stay where it is while voices play it.
* **From samples:** `createSound(channels, sampleRate, samples, frameCount)` (1 or 2 channels, floats from -1 to 1) for sound a game makes itself. A sample that is not a number becomes silence.
* `soundDuration(sound)` is its length in seconds.

Releasing a sound that is playing does not cut it off: the voice holds the samples (or its own file) and plays to the end.

## Voices

`play` and `playAt` return a `Voice`, a handle with a generation like the assets': once the sound ends, the voice is gone, and a stale handle is found out (`isPlaying` says no, `stop` and the
setters return false with a message) and is never taken for a newer voice.

| Call | What it does |
|---|---|
| `play(sound, {volume, pitch, loop, bus})` | From the beginning, in both ears equally |
| `playAt(sound, position, {…, minDistance, maxDistance})` | From a place in the world |
| `stop(voice, fadeSeconds)` | At once, or fading out over that time (the voice counts as not playing from the call, and takes its place until the fade ends) |
| `setVolume`, `setPitch`, `setPosition` | While it plays. `setPosition` is for `playAt` voices only |
| `playMusic(sound, {volume, loop, fadeSeconds})`, `stopMusic`, `music()` | One music at a time: a new one fades in while the old one fades out |
| `stopAll`, `playingCount` | |

Volume goes from 0 to 4 (1 is as the sound was made), pitch from 0.1 to 4 (2 is an octave up and twice as fast). Numbers that are not numbers are taken as 1.

**At most 64 voices play at once.** A new voice over the limit takes the place of one that is fading out, or else of the quietest one that does not loop (quietest as the listener hears it: its volume
times how far it is); if every voice loops, the new one is not played, and `lastError()` says so.

## Where sound comes from, and where it is heard

`playAt` voices have a place. The **listener** is the active camera of the scene (place and direction, read at the end of every frame), or what you set with `setListener(position, forward, up)`
until you call `useCameraAsListener()`. What is heard:

* **Distance:** as loud as it can be up to `minDistance` (1 by default), fading in a straight line to silence at `maxDistance` (50). That is a game's usual choice and it is easy to tune; it is not how
  sound fades in air.
* **Direction:** from the left or right of the listener, by where the voice is. A voice straight ahead or behind is in the middle (there is no front/back cue: it is stereo).
* No Doppler effect, no echo, no blocking by walls (see "Not done").

Coordinates are the engine's (right-handed, Y up, a camera looks down -Z: `conventions.md`), which are miniaudio's too.

## AudioSource

```cpp
engine->scene().create("Lamp").setAudioSource({.sound = hum, .loop = true, .maxDistance = 20});
```

or in a scene file (sounds first, then entities that name them):

```json
{ "sounds": [ { "name": "hum", "file": "hum.ogg" }, { "name": "theme", "file": "theme.ogg", "stream": true } ],
  "entities": [ { "name": "Lamp", "audioSource": { "sound": "hum", "loop": true, "maxDistance": 20 } } ] }
```

The engine looks at the `AudioSource` parts at the end of every frame (`Audio::update`):

* the first frame it sees a part, it starts it, if `playOnStart` (the default) and the part has a sound;
* every frame it follows the entity's **world** place (a lamp that is a child of a moving thing carries its sound along) and applies changes of volume, pitch, loop and distances;
  another sound, bus or `spatial` starts it again;
* a part that ended on its own (not looping) is not started again by itself; `Audio::playSource(entity)` starts it from the beginning, `stopSource` stops it, `isSourcePlaying` asks;
* when the entity or the part goes away, its voice stops.

`spatial = false` plays it flat, from wherever the entity is (music, a menu sound).

## Settings

```cpp
EngineSettings settings = engine->settings();
settings.audio.master = 0.5f;   // 0 to 1
settings.audio.music = 0.8f;    // the Music bus
settings.audio.effects = 1.0f;  // the Effects bus
settings.audio.muted = true;    // silences everything and keeps the volumes
engine->applySettings(settings);
```

What is heard is the voice's volume times its bus's times the master. A voice is on the Effects bus unless it was played with `.bus = AudioBus::Music` (`playMusic` always does). The settings file has
an `audio` section with the same names; a file without one keeps the defaults. The settings are applied once a frame.

## Without a sound device

`EngineConfig::audio.output` is `Auto` (a device, except in a headless engine: nothing to look at, nothing to hear), `Device` or `None`. A device that cannot be opened (no sound card, a server)
is not an error: the engine writes a line to the log and goes on without one. `Audio::hasOutput()` says which it is.

Without a device the mixer is the same but nobody pulls from it, so the engine does it: every frame mixes as much sound as the frame took (at most a quarter of a second, however long the frame was)
and throws it away. Voices therefore start, take their time and end whatever the machine is, and the tests can check `isPlaying` and `playingCount` at the end of a sound.

## Threads

With a device, miniaudio mixes on a thread of its own. That thread only reads numbers (volume, place, ...) that Lens sets from the engine's thread, and **never calls your code**; no callback goes
from the audio thread into a game. Everything you call still comes from the thread that made the engine (`threading.md`).

## Tests

`tests/unit/engine/audio/AudioImpl.test.cpp` mixes without a device and reads what comes out (`AudioImpl::render`): levels, volumes, buses, pitch and resampling, panning, distance, the listener, loops,
fades, the voice limit, stale handles, streams, and the sources of entities. `SoundFile.test.cpp` reads WAV files written by the test and the Ogg Vorbis file in `resources/sounds`, and damages
that one (cut short, bytes changed). stb_vorbis is not written to take hostile files: a file damaged by accident is found out, one made to attack it is not promised to be, so treat sound files as
part of the game and not as input from strangers. The API tests in `tests/api/audio/Audio.test.cpp` use the public interface only.

## Not done, on purpose

* **Effects** (reverb, filters, echo). A chain of signal processing needs a design of where it attaches (per sound, per bus), and has nothing in Collector to try it on.
* **Blocking by walls** (a muffled sound behind a wall): a ray from the listener to each voice with `Physics`, and a filter to muffle it. It needs effects first.
* **Doppler:** it needs a velocity for every source and is turned down or off in most games; miniaudio supports it, so it is a small step when a game asks.
* **Recording** from a microphone: another direction (capture), with permission prompts on every system.
* **A mixer graph** of your own: two buses cover the sliders of an options menu; a general graph is a promise that is hard to change.
* Surround (more than two speakers), and sound that starts at a time you choose (sample-accurate scheduling).
