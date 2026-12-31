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

**Load** next to a drum, or **Load a sound** in the sampler, takes WAV, AIFF, MP3, FLAC and Ogg files. You can also drop a file onto the machine. What you use of them is stored in the project, so one `.jaquitas` file has everything: up to 20 seconds of a sound, or a loop of up to four bars. In the sampler, **Chops** cuts the sound into eight and puts one on each row.

### A loop from a song

![Cutting a loop: the whole song at the top, and the beats of the part that's picked below](docs/screenshots/cutter.png)

Load a song into the sampler, and it finds the beats and draws a line on each. It looks at the first ten minutes or so.

- **Click** where the loop should begin, or **drag** across the beats you want, up to four bars. The handles at both ends jump from beat to beat. Click in the whole song at the top to go somewhere else.
- **Listen** plays it round and round at the tempo of your track. Press Play as well to hear it with everything else.
- If the lines are in the wrong place, there are buttons below to have half or twice as many, or to move them.
- **Use this loop** puts it in the sampler, where it follows the tempo from then on, without changing its pitch. **Trim** takes you back to pick other beats, until you close the app.

A lit step plays the loop from where the music is, so it's always in time: step 1 plays all of it, and a step in the middle brings it in there. It goes on into the next bar if that has step 1 lit. The rows change its pitch. **Chops** plays an eighth of the loop from each row, and those keep to the tempo as well.

For something without beats, such as a voice, choose **One sound** and drag over the part you want.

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
