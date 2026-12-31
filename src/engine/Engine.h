#pragma once

#include "Stretch.h"

#include <atomic>
#include <optional>

namespace house
{
/** Plays a project: the sequencer, the four instruments, the mixer and the effects.

    One thread changes things (the interface) and another calls process (the soundcard). process never waits or allocates. */
class Engine
{
public:
    enum class Mode
    {
        loop,  // the chosen loops, over and over
        song,  // the track, once through
        record // the chosen loops, with the bars counted along the track
    };

    Engine();

    /** Call before process, and never at the same time as it. */
    void prepare (double sampleRate);

    //==============================================================================
    // From the interface

    /** What to play from now on. Another loop, or turning a part on or off, waits for the next bar. Everything else is heard straight away. */
    void set (const Project&);
    void setMode (Mode m) { wantedMode = m; }
    Mode mode() const     { return wantedMode.load (std::memory_order_relaxed); }

    void play();
    void stop();
    /** Starts no more steps, but lets what's sounding ring out. */
    void finish();
    bool isPlaying() const { return shouldPlay.load (std::memory_order_relaxed); }

    /** Moves to a bar of the track, at the end of the current bar if it's playing. */
    void seek (int bar);

    /** Plays one sound right away, for trying it out. */
    void tryDrum (Drum drum)           { triedDrum.store (drum); }
    void tryNote (Part part, int note) { triedNotes[static_cast<std::size_t> (part)].store (note); }

    /** Plays this instead of what's in the sampler, in time with everything else, until it's called with nothing. A loop goes round. */
    void preview (SamplePtr);
    /** Where that loop is, in beats from its start, or -1. */
    float previewPlace() const { return shownPlace.load (std::memory_order_relaxed); }

    /** The built-in sound of the sampler. */
    const SamplePtr& builtInVoice() const { return voice; }

    /** Where it is within the bar, or -1 while it's stopped. */
    int currentStep() const { return shownStep.load (std::memory_order_relaxed); }

    /** The bar of the track, and the loops that play in it, with -1 for a part that's off. */
    struct Bar
    {
        int number = 0;
        std::array<std::int8_t, numParts> loops { -1, -1, -1, -1 };
        bool operator== (const Bar&) const = default;
    };
    Bar currentBar() const;

    /** The loudest a part has been since the last time this was asked. */
    float takePeak (Part part) { return peaks[static_cast<std::size_t> (part)].exchange (0.0f); }

    //==============================================================================
    // From the soundcard

    /** Writes over whatever is in the buffers. */
    void process (float* left, float* right, int numSamples);

    /** How much later than the beat the sound comes out, in samples. */
    int latency() const { return limiter.latency(); }

private:
    using Loops = std::array<std::int8_t, numParts>;

    void takeChanges();
    void updateEffects();
    /** The loops of a bar, or nothing once the track is over. */
    std::optional<Loops> loopsIn (int bar, Mode) const;
    /** Whether the loop that the sampler plays carries on into the bar after this one. */
    bool samplerGoesOn() const;
    /** False once the track is over. */
    bool startBar();
    void startStep();
    void hit (Drum, float velocity);
    void playNote (Part, const NoteStep&);
    void playSampler (const NoteStep&, bool isTried);
    void playPreview();
    /** Where the music is in a loop, in beats from its start, counted from the bar in which the sampler came in. */
    double placeIn (const Sample&) const;
    /** Which bar of a loop to play in this one. */
    int barsIntoLoop() const;
    void silence();
    float pumpGain();
    void show (int bar, const Loops&);

    /** Held only for as long as it takes to copy, and the audio thread doesn't wait for it. */
    class Lock
    {
    public:
        bool tryEnter() { return ! flag.test_and_set (std::memory_order_acquire); }
        void enter()    { while (! tryEnter()) {} }
        void exit()     { flag.clear (std::memory_order_release); }

    private:
        std::atomic_flag flag = ATOMIC_FLAG_INIT;
    };

    struct Sounds
    {
        std::array<SamplePtr, numDrums> drums;
        SamplePtr sampler, preview;
    };

    // Interface thread
    std::array<std::array<SamplePtr, numDrums>, numKits> kits;
    SamplePtr voice, previewed;
    std::vector<SamplePtr> kept; // every sample the audio thread might still be holding

    // Shared
    Lock lock;
    Settings newSettings;
    Sounds newSounds;
    bool changed = false;
    int newPreview = 0; // counts them
    std::atomic<bool> shouldPlay { false }, ringsOut { false };
    std::atomic<Mode> wantedMode { Mode::loop };
    std::atomic<int> wantedBar { -1 }, triedDrum { -1 }, shownStep { -1 };
    std::atomic<float> shownPlace { -1.0f };
    std::array<std::atomic<int>, numParts> triedNotes { -1, -1, -1, -1 };
    std::atomic<std::uint64_t> shownBar { 0 }; // the number and the loops together, so that they always match
    std::array<std::atomic<float>, numParts> peaks { 0.0f, 0.0f, 0.0f, 0.0f };

    // Audio thread
    Settings settings;
    Sounds sounds;
    std::array<Voices, numDrums> drumVoices;
    std::array<float, numDrums> drumLevels {};
    Bass bass;
    Lead lead;
    Stages bassStages, leadStages;
    Voices sampler, previewSound;
    LoopVoices samplerLoop, previewLoop;
    int shownPreview = 0;
    std::array<Tone, numParts> tones;
    Delay echo;
    Reverb room;
    Limiter limiter;
    double rate = 48000.0, untilNextStep = 0.0;
    int step = 0, bar = 0;
    Loops loops { -1, -1, -1, -1 }; // as they were at the start of the bar
    int samplerBars = 0; // how many the sampler has played the same loop for
    double beatInBar = 0.0;
    bool playing = false;
    double sinceKick = 1.0e9, pumpLength = 1.0;
    std::array<float, numParts> faders {}, echoSends {}, roomSends {};
    float smoothing = 1.0f, volume = 0.0f, pump = 0.0f;
};
} // namespace house
