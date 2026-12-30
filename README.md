# Jaquitas

![The mixer: the track at the top, a jog wheel, and a channel each for drums, bass, lead and sampler](docs/screenshots/mixer.png)

A music studio for making classic house on Windows, for people who know their way around a DJ controller but not around studio software.

**[Download Jaquitas for Windows](https://github.com/a-krautwald/jaquitas-daw/releases/latest)** (64-bit Windows 10 or later). Get the file ending in `windows-x64.zip`, extract it, and open **Jaquitas.exe**. There's nothing to install. The app isn't signed, so Windows may say that it protected your PC: choose **More info**, then **Run anyway**.

This is an early prototype.

## Making a track

It opens on an empty drum machine. Light up some steps, press Play, and go on to the bass, the lead and the sampler with the buttons above. The display at the top left has five sample projects to listen to and take apart.

- **Drums, Bass, Lead** and **Sampler** open a machine each. Click or drag to light up steps, and right-click for an accent. The drum machine changes its looks along with its kit.
- **Pitch** goes an octave down or up, for each drum and for the whole kit.
- **Sound**, on the bass and the lead, swaps the steps for the rest of the synth: its waves, filter, envelope, drive and chorus. When nothing is playing, you hear a note as you let go of a knob.
- **Mixer** has a channel for each of them, with four pads for its loops.
- **Pads** choose the loop that a channel plays. It comes in at the next bar, and pressing the lit pad turns the channel off.
- **High, Mid, Low, Filter** and the **fader** work as they do on a DJ mixer. **Pump** ducks everything but the drums at each kick.
- **Loops** and **Track** choose what Play plays: the pads, or the track at the top.
- **Record** writes what you play with the pads into the track, bar by bar, from where you are. You can also click blocks in and out by hand.
- **Save WAV** writes the whole track, or a number of bars of the loops, to `Music\Jaquitas`, at 44.1 kHz and 24 bits.

Every note is in A minor, so none of them can be wrong. Double-click a knob to reset it.

| Key | Action |
| --- | --- |
| Space | Play or stop |
| Home | Back to the start of the track |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+S, Ctrl+O | Save, open |
| Esc | Back to the mixer |

![The drum machine with its 808 kit](docs/screenshots/drums.png)

![The sound page of the lead: wave, filter, envelope and effects](docs/screenshots/sound.png)

### Your own sounds

**Load** next to a drum, or **Load a sound** in the sampler, takes WAV, AIFF, MP3, FLAC and Ogg files, up to 20 seconds of each. You can also drop a file onto the machine. They're stored in the project, so one `.jaquitas` file has everything. In the sampler, **Chops** cuts the sound into eight and puts one on each row.

The drums and the built-in voice are generated from scratch in code. There are no recordings of the original machines in them, and Jaquitas has nothing to do with their makers.

## Good to know

- It always starts empty, but what was there when it last closed isn't lost, saved or not: pick **Carry on with last time's track** in the display at the top left.
- If you hear nothing, press **Sound** and choose your speakers or headphones.
- At the start it asks GitHub whether there's a newer version. Nothing about you or your music is sent.

## Building

Needs CMake 3.22 and a C++20 compiler, which on Windows is Visual Studio 2022 or later with the C++ workload. JUCE is downloaded.

```
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

- `src/engine` makes the sound, and depends on neither JUCE nor the interface.
- `src/app/Studio` is everything a person can do to a project, without a window.
- The rest of `src/app` is the interface.

`ui_snapshot <folder>` draws every screen to PNG files.

A version is published when its number in `CMakeLists.txt` reaches `main` along with notes in `docs/releases`.

## Licence

[AGPLv3](LICENSE), as [JUCE](https://juce.com) is. The echo, reverb, filters and updater come from [Guitar Rack](https://github.com/a-krautwald/guitar-rack). The lettering is [Barlow Condensed](assets/fonts/BarlowCondensed-OFL.txt), [Michroma](assets/fonts/Michroma-OFL.txt) and [DSEG](assets/fonts/DSEG-OFL.txt).
