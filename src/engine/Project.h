#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/** Everything that makes up a piece of music, as plain data. Nothing in src/engine depends on JUCE or on the interface. */
namespace house
{
constexpr int numSteps = 16, numLoops = 4, numNotes = 8, numBars = 192, barsInPhrase = 8, numPhrases = numBars / barsInPhrase;
constexpr int stepsInBeat = 4, beatsInBar = 4, maxClipBars = 4; // a clip is a loop cut out of a song

enum Drum { kick, clap, snare, closedHat, openHat, percussion, numDrums };
enum Kit { kit707, kit808, kit909, numKits };
enum class Hit : std::uint8_t { off, normal, accent };

/** Everything plays the notes of A minor, from A to the A above, so that none of them can be wrong. */
constexpr std::array<int, numNotes> scale { 0, 2, 3, 5, 7, 8, 10, 12 };
constexpr int lowestNote = 33; // A1, 55 Hz

struct DrumLoop
{
    std::array<std::array<Hit, numSteps>, numDrums> hits {};
    bool operator== (const DrumLoop&) const = default;
};

struct NoteStep
{
    std::int8_t note = -1; // position in the scale, or -1 for a rest
    bool accent = false;
    bool slide = false; // glides here from the note before
    bool operator== (const NoteStep&) const = default;
};

using NoteLoop = std::array<NoteStep, numSteps>;

/** Pitch knobs reach an octave to either side. */
constexpr float semitonesOf (float knob) { return 24.0f * (knob - 0.5f); }

/** Knobs go from 0 to 1. */
struct DrumSound
{
    float level = 0.75f, tune = 0.5f, length = 1.0f;
    bool operator== (const DrumSound&) const = default;
};

struct BassSound
{
    enum Wave { deep, saw, square, triangle, numWaves };
    int wave = deep;
    float brightness = 0.4f, squelch = 0.35f, bite = 0.5f, length = 0.4f;
    int octave = 0; // from -1 to 1
    float sub = 0.0f, fat = 0.0f;
    float sweep = 0.5f; // how long the bite lasts, next to the note
    float attack = 0.0f, sustain = 0.0f, release = 0.3f;
    float drive = 0.0f, chorus = 0.0f;
    bool operator== (const BassSound&) const = default;
};

struct LeadSound
{
    enum Wave { saw, organ, keys, square, triangle, numWaves };
    int wave = saw;
    bool chords = true; // or single notes
    float tone = 0.5f, length = 0.35f;
    int octave = 0; // from -1 to 1
    float fat = 0.5f, squelch = 0.0f, bite = 0.5f;
    float sweep = 0.5f; // how long the bite lasts, next to the note
    float attack = 0.0f, sustain = 0.0f, release = 0.3f;
    float drive = 0.0f, chorus = 0.0f;
    bool operator== (const LeadSound&) const = default;
};

struct SamplerSound
{
    bool chops = false; // each row plays an eighth of the sound, instead of the whole sound at another pitch
    float pitch = 0.5f, start = 0.0f, length = 1.0f;
    bool operator== (const SamplerSound&) const = default;
};

/** One strip of the mixer. At 0.5 the tone knobs do nothing. */
struct Channel
{
    float level = 0.75f, high = 0.5f, mid = 0.5f, low = 0.5f;
    float filter = 0.5f; // takes away the top below 0.5, and the bottom above it
    float echo = 0.0f, room = 0.0f; // how much of it is sent to these
    bool operator== (const Channel&) const = default;
};
enum Part { drumPart, bassPart, leadPart, samplerPart, numParts };

/** Which loop each part plays in every bar, or -1 for none. */
using Song = std::array<std::array<std::int8_t, numBars>, numParts>;

/** The part that the audio thread gets a copy of at every change, so there are no pointers in it. */
struct Settings
{
    static constexpr float slowest = 90.0f, fastest = 150.0f;

    float bpm = 124.0f, swing = 0.25f, pump = 0.5f, volume = 0.85f;
    int kit = kit909;
    float drumPitch = 0.5f; // of the whole kit, on top of each drum's own
    std::array<int, numParts> loop {};         // the ones that are chosen
    std::array<bool, numParts> on { true, true, false, false }; // whether they're heard
    std::array<Channel, numParts> channels {};
    std::array<DrumLoop, numLoops> drumLoops {};
    std::array<std::array<NoteLoop, numLoops>, numParts> noteLoops {}; // not used for the drums
    std::array<DrumSound, numDrums> drums {};
    BassSound bass {};
    LeadSound lead {};
    SamplerSound sampler {};
    Song song = silence();

    static constexpr Song silence()
    {
        Song s {};
        for (auto& part : s)
            part.fill (-1);
        return s;
    }
    bool operator== (const Settings&) const = default;
};

/** A recorded sound. Never changes once it's made, so threads can share it. */
struct Sample
{
    std::string name;
    double rate = 48000.0;
    std::vector<float> left, right; // right is empty for a mono sound

    /** For a loop: where each of its beats is, in samples, and where it ends. It follows the tempo of the project. */
    std::vector<double> beats;
    struct Onset
    {
        double at, beat; // in samples, and in beats from the start of the loop
    };
    std::vector<Onset> onsets; // where its sounds begin

    bool isLoop() const { return beats.size() > 1; }
    int numBeats() const { return isLoop() ? static_cast<int> (beats.size()) - 1 : 0; }
};
using SamplePtr = std::shared_ptr<const Sample>;

struct Project
{
    Settings settings;
    std::array<SamplePtr, numDrums> samples {}; // the user's own, in place of the kit's
    SamplePtr samplerSound; // the user's own, in place of the built-in voice
    bool operator== (const Project&) const = default;
};

//==============================================================================
/** The number of bars up to the last one with anything in it. */
int lengthOf (const Song&);

/** What DJs call the parts of a track, as rekordbox does. */
enum class Phrase { none, intro, up, chorus, down, outro };
/** Works out what each phrase is from which parts play in it. */
std::array<Phrase, numPhrases> phrasesOf (const Song&);

//==============================================================================
/** Nothing in it yet, but every part is on and mixed, so whatever is put in is heard. */
Project makeBlank();

struct Template
{
    const char* name;
    const char* description;
};
constexpr std::array<Template, 5> templates { { { "Classic house", "909 drums, offbeat bass and stabs" },
                                                { "Deep house", "707 drums, warm bass and keys" },
                                                { "Acid house", "808 drums, squelchy bass and organ" },
                                                { "Chicago jack", "707 drums, a jumping bass and a chopped voice" },
                                                { "Disco house", "909 drums, a walking bass and busy chords" } } };
/** A complete track to listen to, take apart and change. */
Project makeTemplate (int);

/** Lays out a whole track: 0 has a long intro and one big breakdown, 1 brings in one sound at a time, and 2 has everything from the first beat. */
constexpr int numShapes = 3;
Song makeSong (int shape);

/** A new loop that's different every time, but keeps to what works in house. */
void surprise (Settings&, Part, int loop, std::uint32_t seed);
void clear (Settings&, Part, int loop);
} // namespace house
