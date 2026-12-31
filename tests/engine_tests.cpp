#include "engine/Beats.h"
#include "engine/Drums.h"
#include "engine/Engine.h"

#include <cstdio>
#include <functional>
#include <limits>
#include <string>

using namespace house;

namespace
{
int failures = 0;

void check (bool ok, const std::string& what)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    failures += ok ? 0 : 1;
}

struct Sound
{
    std::vector<float> left, right;
    float peak (std::size_t from = 0, std::size_t to = std::numeric_limits<std::size_t>::max()) const
    {
        auto p = 0.0f;
        for (auto i = from; i < std::min (to, left.size()); ++i)
            p = std::max ({ p, std::abs (left[i]), std::abs (right[i]) });
        return p;
    }
    bool isFinite() const
    {
        return std::all_of (left.begin(), left.end(), [] (float x) { return std::isfinite (x); })
               && std::all_of (right.begin(), right.end(), [] (float x) { return std::isfinite (x); });
    }
};

void play (Engine& engine, Sound& out, int samples, int block = 256)
{
    const auto start = out.left.size();
    out.left.resize (start + static_cast<std::size_t> (samples));
    out.right.resize (out.left.size());
    for (int done = 0; done < samples; done += block)
        engine.process (out.left.data() + start + done, out.right.data() + start + done, std::min (block, samples - done));
}

/** How strong one frequency is. */
double strength (const std::vector<float>& x, double hz, double rate, std::size_t from, std::size_t length)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = 0; i < length && from + i < x.size(); ++i)
    {
        const auto window = 0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (i) / static_cast<double> (length));
        const auto angle = 2.0 * pi * hz * static_cast<double> (i) / rate;
        re += window * static_cast<double> (x[from + i]) * std::cos (angle);
        im += window * static_cast<double> (x[from + i]) * std::sin (angle);
    }
    return std::sqrt (re * re + im * im);
}

double strongest (const std::vector<float>& x, double rate, std::size_t from, std::size_t length, double lowest, double highest)
{
    double best = 0.0, found = 0.0;
    for (auto hz = lowest; hz < highest; hz *= 1.004)
        if (const auto s = strength (x, hz, rate, from, length); s > best)
        {
            best = s;
            found = hz;
        }
    return found;
}

/** Where most of the sound is, in Hz. */
double brightness (const std::vector<float>& x)
{
    double total = 0.0, weighted = 0.0;
    for (auto hz = 40.0; hz < 20000.0; hz *= 1.06)
    {
        const auto s = strength (x, hz, 48000.0, 0, std::min<std::size_t> (x.size(), 12000)) * hz;
        total += s;
        weighted += s * std::log (hz);
    }
    return std::exp (weighted / total);
}

/** All four parts of a template, at once. */
Project everything (int index = 0)
{
    auto p = makeTemplate (index);
    p.settings.on.fill (true);
    return p;
}

/** Only a click on the chosen steps, for measuring when things happen. */
Project clicks (std::initializer_list<int> steps)
{
    Project p;
    p.settings.pump = 0.0f;
    p.settings.swing = 0.0f;
    p.settings.on = { true, false, false, false };
    p.settings.bpm = 120.0f; // 6000 samples a step
    for (const auto s : steps)
        p.settings.drumLoops[0].hits[clap][static_cast<std::size_t> (s)] = Hit::accent;
    auto click = std::make_shared<Sample>();
    click->left = { 0.6f };
    p.samples[clap] = click;
    return p;
}

std::vector<int> onsets (const Sound& sound)
{
    std::vector<int> found;
    for (std::size_t i = 0; i < sound.left.size(); ++i)
        if (std::abs (sound.left[i]) > 0.05f && (found.empty() || static_cast<int> (i) > found.back() + 100))
            found.push_back (static_cast<int> (i));
    return found;
}

//==============================================================================
void testKits()
{
    for (const auto kit : { kit707, kit808, kit909 })
        for (int d = 0; d < numDrums; ++d)
        {
            const auto drum = static_cast<Drum> (d);
            const auto s = makeDrum (kit, drum);
            auto peak = 0.0f, average = 0.0f;
            auto finite = true;
            for (const auto x : s->left)
            {
                finite = finite && std::isfinite (x);
                peak = std::max (peak, std::abs (x));
                average += x / static_cast<float> (s->left.size());
            }
            const auto name = std::to_string (kit == kit707 ? 707 : kit == kit808 ? 808 : 909) + " " + nameOf (kit, drum);
            const auto centre = brightness (s->left);
            const auto right = drum == kick ? centre < 400.0 : drum == closedHat || drum == openHat ? centre > 5000.0 : centre > 300.0 && centre < 14000.0;
            check (finite && peak > 0.9f && peak <= 0.96f && std::abs (average) < 0.02f && std::abs (s->left.back()) < 1.0e-4f && right,
                   name + ": centred on " + std::to_string (static_cast<int> (centre)) + " Hz, " + std::to_string (s->left.size() / 48) + " ms");
            check (makeDrum (kit, drum)->left == s->left, name + " is the same every time");
        }
    const auto tail = [] (Kit kit) { return strongest (makeDrum (kit, kick)->left, 48000.0, 4800, 9600, 30.0, 200.0); };
    std::printf ("     kicks settle at %.0f, %.0f and %.0f Hz\n", tail (kit707), tail (kit808), tail (kit909));
    check (tail (kit808) > 45.0 && tail (kit808) < 53.0, "the 808 kick hums at its usual pitch");
}

void testTiming()
{
    Engine engine;
    engine.prepare (48000.0);
    engine.set (clicks ({ 0, 1, 4, 15 }));
    engine.play();
    Sound sound;
    play (engine, sound, 96000 + 1000);
    const auto late = engine.latency();
    std::vector<int> expected { 0, 6000, 24000, 90000, 96000 };
    for (auto& e : expected)
        e += late;
    check (onsets (sound) == expected, "steps land on the exact sample, bar after bar");

    auto swung = clicks ({ 0, 1, 2, 3 });
    swung.settings.swing = 1.0f;
    Engine other;
    other.prepare (48000.0);
    other.set (swung);
    other.play();
    Sound second;
    play (other, second, 24000);
    expected = { 0, 8000, 12000, 20000 };
    for (auto& e : expected)
        e += late;
    check (onsets (second) == expected, "full swing makes triplets");

    // A tempo whose steps aren't whole samples
    auto odd = clicks ({ 0 });
    odd.settings.bpm = 123.0f;
    Engine third;
    third.prepare (44100.0);
    third.set (odd);
    third.play();
    const auto bar = 240.0 / 123.0 * 44100.0;
    Sound skipped, last;
    play (third, skipped, static_cast<int> (bar * 100.0) - 1000, 512);
    play (third, last, 2000);
    const auto found = onsets (last);
    const auto wanted = bar * 100.0 - (static_cast<int> (bar * 100.0) - 1000) + third.latency();
    check (found.size() == 1 && std::abs (found[0] - wanted) <= 2.0, "the beat doesn't drift over 100 bars");
}

void testBlockSizes()
{
    const auto run = [] (int block)
    {
        Engine engine;
        engine.prepare (48000.0);
        engine.set (everything());
        engine.play();
        Sound s;
        play (engine, s, 200000, block);
        return s.left;
    };
    const auto one = run (480);
    check (one == run (37) && one == run (4096), "it sounds the same whatever the soundcard's buffer size");
}

void testLoopsWaitForTheBar()
{
    auto p = clicks ({ 0, 8 });
    p.settings.drumLoops[1].hits[clap][4] = Hit::accent;
    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.play();
    Sound sound;
    play (engine, sound, 10000);
    p.settings.loop[drumPart] = 1;
    engine.set (p);
    play (engine, sound, 80000);
    check (engine.currentBar().loops[drumPart] == 0, "another loop waits");
    play (engine, sound, 90000);
    check (engine.currentBar().loops[drumPart] == 1, "and comes in at the next bar");
    p.settings.on[drumPart] = false;
    engine.set (p);
    play (engine, sound, 96000);
    check (engine.currentBar().loops[drumPart] == -1, "turning a part off waits for the bar too");
    const auto late = engine.latency();
    check (onsets (sound) == std::vector<int> { late, 48000 + late, 96000 + 24000 + late }, "so that every bar is whole");
    engine.stop();
    play (engine, sound, 1000);
    check (engine.currentStep() == -1, "and it stops");
}

void testBass()
{
    for (const auto wave : { 0, 1 })
    {
        Project p;
        p.settings.on = { false, true, false, false };
        p.settings.bpm = 90.0f;
        p.settings.bass = { wave, 0.2f, 0.4f, 0.1f, 1.0f };
        p.settings.noteLoops[bassPart][0][0].note = 4; // E2
        p.settings.noteLoops[bassPart][0][8] = { 0, false, true };
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.play();
        Sound s;
        play (engine, s, 128000);
        const auto first = strongest (s.left, 48000.0, 10000, 24000, 45.0, 140.0), second = strongest (s.left, 48000.0, 72000, 24000, 45.0, 140.0);
        check (std::abs (first - 82.41) < 0.7 && std::abs (second - 55.0) < 0.6,
               std::string (wave == 0 ? "deep" : "acid") + " bass is in tune: " + std::to_string (first) + " and " + std::to_string (second));

        // How much there is at frequencies that don't belong to the note, which is what bad digital waves sound like
        const auto wanted = strength (s.left, 82.41, 48000.0, 10000, 24000), between = strength (s.left, 82.41 * 40.5, 48000.0, 10000, 24000);
        check (between < wanted * 0.001, "and clean between its overtones");
    }
}

/** One long note of a synth at 90 bpm, on its own. A note low on the first step, and nothing else. */
Project oneNote (Part part)
{
    Project p;
    p.settings.on = {};
    p.settings.on[part] = true;
    p.settings.bpm = 90.0f; // 8000 samples a step
    p.settings.pump = 0.0f;
    p.settings.noteLoops[part][0][0].note = 0;
    p.settings.lead.chords = false;
    return p;
}

Sound render (const Project& p, int samples)
{
    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.play();
    Sound s;
    play (engine, s, samples);
    return s;
}

void testWaves()
{
    for (int wave = 0; wave < BassSound::numWaves; ++wave)
        for (int octave = -1; octave <= 1; ++octave)
        {
            auto p = oneNote (bassPart);
            p.settings.bass = { wave, 0.7f, 0.1f, 0.2f, 1.0f, octave };
            const auto wanted = 55.0 * std::exp2 (octave);
            const auto s = render (p, 48000);
            const auto found = strongest (s.left, 48000.0, 8000, 32000, 0.8 * wanted, 1.2 * wanted);
            check (std::abs (found / wanted - 1.0) < 0.01, "bass wave " + std::to_string (wave) + " is in tune: " + std::to_string (found));
            check (strength (s.left, wanted * 60.5, 48000.0, 8000, 32000) < 0.001 * strength (s.left, wanted, 48000.0, 8000, 32000), "and clean between its overtones");
        }
    for (int wave = 0; wave < LeadSound::numWaves; ++wave)
        for (int octave = -1; octave <= 1; ++octave)
        {
            auto p = oneNote (leadPart);
            p.settings.lead = { wave, false, 0.5f, 1.0f, octave };
            const auto wanted = 440.0 * std::exp2 (octave);
            const auto s = render (p, 48000);
            const auto found = strongest (s.left, 48000.0, 4000, 24000, 0.8 * wanted, 1.2 * wanted);
            check (std::abs (found / wanted - 1.0) < 0.008, "lead wave " + std::to_string (wave) + " is in tune: " + std::to_string (found));
            p.settings.lead.fat = 0.0f;
            const auto thin = render (p, 48000);
            check (strength (thin.left, wanted * 7.5, 48000.0, 4000, 24000) < 0.002 * strength (thin.left, wanted, 48000.0, 4000, 24000), "and clean between its overtones");
        }
}

void testEnvelope()
{
    for (const auto part : { bassPart, leadPart })
    {
        const auto name = std::string (part == bassPart ? "bass: " : "lead: ");
        const auto with = [part] (float attack, float length, float sustain, float release)
        {
            auto p = oneNote (part);
            const auto put = [&] (auto& s) { s.attack = attack; s.length = length; s.sustain = sustain; s.release = release; };
            put (p.settings.bass);
            put (p.settings.lead);
            return render (p, 96000);
        };
        const auto pluck = with (0.0f, 0.0f, 0.0f, 0.0f), swell = with (0.7f, 0.5f, 0.5f, 0.3f), held = with (0.0f, 0.0f, 1.0f, 0.0f), ringing = with (0.0f, 0.0f, 1.0f, 1.0f);
        const auto top = pluck.peak();
        check (pluck.peak (0, 2400) > 0.9f * top && pluck.peak (24000, 30000) < 0.02f * top, name + "a short pluck starts at once and is soon gone");
        check (swell.peak (0, 1500) < 0.2f * swell.peak() && swell.peak (18000, 26000) > 0.6f * swell.peak(), name + "an attack swells up, and gets to the top");
        check (held.peak (6000, 7800) > 0.4f * held.peak() && held.peak (12000, 16000) < 0.02f * held.peak(), name + "sustain holds the note for its step, and then lets go");
        check (ringing.peak (20000, 26000) > 0.25f * ringing.peak(), name + "a long release lets it ring on");

        // Changing it all while it sounds must not click.
        auto p = oneNote (part);
        p.settings.bass.sustain = p.settings.lead.sustain = 1.0f;
        p.settings.bass.release = p.settings.lead.release = 1.0f;
        p.settings.bass.brightness = p.settings.bass.squelch = p.settings.bass.bite = 0.0f;
        p.settings.lead.wave = LeadSound::triangle;
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.play();
        Sound s;
        play (engine, s, 10000);
        const auto jump = [&s] (std::size_t from, std::size_t to)
        {
            auto most = 0.0f;
            for (auto i = from; i < to; ++i)
                most = std::max (most, std::abs (s.left[i] - 2.0f * s.left[i - 1] + s.left[i - 2]));
            return most;
        };
        const auto before = jump (4000, 9900);
        p.settings.bass.sustain = p.settings.lead.sustain = 0.4f;
        engine.set (p);
        play (engine, s, 4000);
        check (jump (9950, 14000) < 2.0f * before, name + "turning the sustain doesn't click");
    }
}

void testStages()
{
    for (const auto part : { bassPart, leadPart })
    {
        const auto name = std::string (part == bassPart ? "bass: " : "lead: ");
        auto p = oneNote (part);
        p.settings.bass = { BassSound::triangle, 0.6f, 0.0f, 0.0f, 1.0f };
        p.settings.lead = { LeadSound::triangle, false, 0.6f, 1.0f };
        p.settings.lead.fat = 0.0f;
        const auto hz = part == bassPart ? 55.0 : 440.0;
        const auto clean = render (p, 48000);
        const auto energy = [] (const std::vector<float>& x)
        {
            double sum = 0.0;
            for (const auto v : x)
                sum += static_cast<double> (v) * static_cast<double> (v);
            return std::sqrt (sum / static_cast<double> (x.size()));
        };
        for (const auto amount : { 0.1f, 0.5f, 1.0f })
        {
            p.settings.bass.drive = p.settings.lead.drive = amount;
            const auto driven = render (p, 48000);
            const auto louder = 20.0 * std::log10 (energy (driven.left) / energy (clean.left));
            const auto overtones = [hz] (const Sound& s)
            {
                const auto at = [&] (double times) { return strength (s.left, times * hz, 48000.0, 4000, 24000); };
                return (at (3.0) + at (5.0) + at (7.0)) / at (1.0);
            };
            check (driven.isFinite() && std::abs (louder) < 9.0, name + "drive at " + std::to_string (amount) + " changes the level by " + std::to_string (louder) + " dB");
            if (amount > 0.9f)
                check (overtones (driven) > 1.5 * overtones (clean), "and adds overtones: " + std::to_string (overtones (clean)) + " to " + std::to_string (overtones (driven)));
            check (strength (driven.left, 7.5 * hz, 48000.0, 4000, 24000) < 0.004 * strength (driven.left, hz, 48000.0, 4000, 24000), "but nothing between them");
        }
        p.settings.bass.drive = p.settings.lead.drive = 0.0f;
        p.settings.bass.chorus = p.settings.lead.chorus = 1.0f;
        p.settings.bass.wave = BassSound::saw;
        p.settings.lead.wave = LeadSound::saw;
        const auto wide = render (p, 48000);
        std::vector<float> sides;
        for (std::size_t i = 0; i < wide.left.size(); ++i)
            sides.push_back (wide.left[i] - wide.right[i]);
        check (wide.isFinite() && energy (sides) > 0.08 * energy (wide.left), name + "chorus makes it wide: " + std::to_string (energy (sides) / energy (wide.left)));
        if (part == bassPart)
            check (strength (sides, hz, 48000.0, 4000, 24000) < 0.35 * strength (wide.left, hz, 48000.0, 4000, 24000), "but the bottom stays in the middle");
    }
}

void testDrumPitch()
{
    auto tone = std::make_shared<Sample>();
    for (int i = 0; i < 48000; ++i)
        tone->left.push_back (0.5f * static_cast<float> (std::sin (2.0 * pi * 400.0 * i / 48000.0)));
    const auto pitch = [&tone] (float own, float kit)
    {
        auto p = clicks ({ 0 });
        p.samples[clap] = tone;
        p.settings.drums[clap].tune = own;
        p.settings.drumPitch = kit;
        return strongest (render (p, 20000).left, 48000.0, 2000, 12000, 90.0, 1700.0);
    };
    check (std::abs (pitch (0.5f, 0.5f) - 400.0) < 3.0, "a drum plays as it is with its pitch in the middle");
    check (std::abs (pitch (1.0f, 0.5f) - 800.0) < 6.0 && std::abs (pitch (0.0f, 0.5f) - 200.0) < 2.0, "and an octave up or down at the ends");
    check (std::abs (pitch (0.5f, 1.0f) - 800.0) < 6.0 && std::abs (pitch (0.25f, 0.25f) - 200.0) < 2.0, "the pitch of the kit comes on top");
}

void testExtremes()
{
    for (const auto rate : { 44100.0, 192000.0 })
        for (const auto knob : { 0.0f, 1.0f })
        {
            auto p = everything();
            auto& s = p.settings;
            s.loop = { 3, 3, 3, 3 };
            s.volume = 1.0f;
            s.bpm = knob > 0.5f ? Settings::fastest : Settings::slowest;
            s.swing = s.pump = knob;
            for (auto& d : s.drums)
                d = { 1.0f, knob, knob };
            s.drumPitch = knob;
            for (auto& c : s.channels)
                c = { 1.0f, knob, knob, knob, knob > 0.5f ? 0.5f : 0.0f, knob, knob };
            const auto octave = knob > 0.5f ? 1 : -1;
            s.bass = { BassSound::saw, knob, knob, knob, knob, octave, knob, knob, knob, knob, knob, knob, knob, knob };
            s.lead = { knob > 0.5f ? LeadSound::organ : LeadSound::saw, true, knob, knob, octave, knob, knob, knob, knob, knob, knob, knob, knob, knob };
            s.sampler = { knob > 0.5f, knob, knob, knob };
            Engine engine;
            engine.prepare (rate);
            engine.set (p);
            engine.play();
            Sound sound;
            play (engine, sound, static_cast<int> (rate * 4.0));
            for (auto& c : p.settings.channels)
                c = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
            engine.set (p);
            play (engine, sound, static_cast<int> (rate * 2.0));
            check (sound.isFinite() && sound.peak() <= 0.891f, "all knobs at " + std::to_string (static_cast<int> (knob)) + ", " + std::to_string (static_cast<int> (rate)) + " Hz: peak " + std::to_string (sound.peak()));
            engine.stop();
            play (engine, sound, static_cast<int> (rate * 8.0));
            check (sound.peak (sound.left.size() - 100) < 1.0e-3f, "and quiet once it's stopped");
        }
}

void testTone()
{
    const auto loudnessAt = [] (std::function<void (Channel&)> change, double hz)
    {
        Tone tone;
        tone.prepare (48000.0);
        Channel c;
        change (c);
        std::vector<float> out;
        for (int i = 0; i < 24000; ++i)
        {
            const auto x = static_cast<float> (std::sin (2.0 * pi * hz * i / 48000.0));
            out.push_back (tone.process ({ x, x }, c).left);
        }
        return 20.0 * std::log10 (strength (out, hz, 48000.0, 12000, 12000) / 3000.0 + 1.0e-9);
    };
    check (std::abs (loudnessAt ([] (Channel&) {}, 60.0)) < 0.1 && std::abs (loudnessAt ([] (Channel&) {}, 12000.0)) < 0.1, "tone knobs in the middle change nothing");
    check (loudnessAt ([] (Channel& c) { c.low = 0.0f; }, 50.0) < -20.0, "low turned down takes the bass out");
    check (loudnessAt ([] (Channel& c) { c.high = 0.0f; }, 14000.0) < -20.0, "high turned down takes the treble out");
    check (loudnessAt ([] (Channel& c) { c.filter = 0.15f; }, 5000.0) < -30.0 && loudnessAt ([] (Channel& c) { c.filter = 0.15f; }, 60.0) > -2.0, "filter to the left keeps the bottom");
    check (loudnessAt ([] (Channel& c) { c.filter = 0.85f; }, 60.0) < -30.0 && loudnessAt ([] (Channel& c) { c.filter = 0.85f; }, 9000.0) > -2.0, "filter to the right keeps the top");
}

void testSamples()
{
    auto own = std::make_shared<Sample>();
    own->rate = 22050.0;
    for (int i = 0; i < 22050; ++i)
        own->left.push_back (0.5f * static_cast<float> (std::sin (2.0 * pi * 440.0 * i / 22050.0)));
    Project p;
    p.settings.on = { true, false, false, false };
    p.settings.drumLoops[0].hits[kick][0] = Hit::accent;
    p.samples[kick] = own;
    std::weak_ptr<const Sample> watch = own;
    own.reset();

    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.play();
    Sound s;
    play (engine, s, 24000);
    const auto hz = strongest (s.left, 48000.0, 4000, 16000, 200.0, 900.0);
    check (std::abs (hz - 440.0) < 2.0, "your own sound plays at its own pitch, whatever its sample rate: " + std::to_string (hz));

    p.samples[kick] = nullptr;
    engine.set (p);
    check (! watch.expired(), "a sound that's still playing is kept");
    play (engine, s, 200000);
    engine.set (p);
    check (watch.expired(), "and freed by the interface once nothing plays it");

    // A tried sound is heard without pressing play
    Engine quiet;
    quiet.prepare (48000.0);
    quiet.tryDrum (snare);
    Sound tried;
    play (quiet, tried, 4800);
    check (tried.peak() > 0.05f, "a drum can be tried while it's stopped");
    quiet.tryNote (bassPart, 3);
    Sound note;
    play (quiet, note, 48000);
    check (note.peak (0, 4800) > 0.05f, "and so can a note");
}

void testLead()
{
    for (int wave = 0; wave < LeadSound::numWaves; ++wave)
    {
        Project p;
        p.settings.on = { false, false, true, false };
        p.settings.bpm = 90.0f;
        p.settings.noteLoops[leadPart][0][0].note = 0;
        p.settings.lead = { wave, true, 0.5f, 1.0f };
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.play();
        Sound s;
        play (engine, s, 48000);
        const auto at = [&s] (double hz) { return strength (s.left, hz, 48000.0, 6000, 24000); };
        const auto chord = std::min ({ at (220.0), at (261.63), at (329.63), at (392.0) });
        check (s.isFinite() && chord > 8.0 * at (233.08) && chord > 8.0 * at (277.18), "lead " + std::to_string (wave) + " plays A, C, E and G together");
    }
}

void testSamplerChops()
{
    // Eight stretches, each louder than the one before
    auto stairs = std::make_shared<Sample>();
    for (int i = 0; i < 48000; ++i)
        stairs->left.push_back (0.1f * static_cast<float> (1 + i / 6000) * (i % 48 < 24 ? 1.0f : -1.0f));
    Project p;
    p.samplerSound = stairs;
    p.settings.on = { false, false, false, true };
    p.settings.pump = 0.0f;
    p.settings.volume = 0.6f;
    p.settings.bpm = 90.0f; // 8000 samples a step
    p.settings.sampler.chops = true;
    for (std::size_t i = 0; i < 8; ++i)
        p.settings.noteLoops[samplerPart][0][2 * i].note = static_cast<std::int8_t> (7 - i);
    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.play();
    Sound s;
    play (engine, s, 128000);
    auto right = true;
    for (std::size_t i = 0; i < 8; ++i)
    {
        const auto level = s.peak (i * 16000 + 2000, i * 16000 + 4000);
        const auto first = s.peak (2000, 4000);
        right = right && std::abs (level / first - static_cast<float> (8 - i) / 8.0f) < 0.02f && (i == 0 || s.peak (i * 16000 + 7000, i * 16000 + 15000) < 1.0e-3f);
    }
    check (right, "chopping plays one eighth of a sound for each row, and stops there");
}

void testEchoFollowsTheTempo()
{
    auto p = clicks ({ 0 });
    p.settings.channels[drumPart].echo = 1.0f;
    auto burst = std::make_shared<Sample>();
    burst->left.assign (40, 0.5f);
    p.samples[clap] = burst;
    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.play();
    Sound s;
    play (engine, s, 24000);
    std::size_t loudest = 10000;
    for (std::size_t i = 10000; i < s.left.size(); ++i)
        if (std::abs (s.left[i]) > std::abs (s.left[loudest]))
            loudest = i;
    check (std::abs (s.left[loudest]) > 0.02f && std::abs (static_cast<int> (loudest) - 18000 - engine.latency()) < 100, "the echo comes three steps later: " + std::to_string (loudest));
}

void testSong()
{
    auto p = clicks ({ 0 });
    p.settings.drumLoops[1].hits[clap][4] = Hit::accent;
    p.settings.song[drumPart][0] = 0;
    p.settings.song[drumPart][2] = 1;
    check (lengthOf (p.settings.song) == 3, "a track ends after the last bar with something in it");
    Engine engine;
    engine.prepare (48000.0);
    engine.set (p);
    engine.setMode (Engine::Mode::song);
    engine.play();
    Sound s;
    const auto late = engine.latency();
    play (engine, s, 96000 * 2 + 1000);
    check (engine.currentBar().number == 2 && engine.currentBar().loops[drumPart] == 1, "the bar and its loops are shown");
    play (engine, s, 96000 * 2);
    check (onsets (s) == std::vector<int> { late, 96000 * 2 + 24000 + late }, "the track plays each bar's loop once");
    check (! engine.isPlaying() && engine.currentStep() == -1 && engine.currentBar().number == 0, "and then stops and goes back to the start");

    engine.seek (2);
    Sound t;
    play (engine, t, 256);
    check (engine.currentBar().number == 2, "it can be moved while it's stopped");
    engine.play();
    play (engine, t, 50000);
    check (onsets (t) == std::vector<int> { 256 + 24000 + late }, "and plays from there");
    engine.stop();
    play (engine, t, 256);
    check (engine.currentBar().number == 2, "stopping stays in that bar");

    engine.setMode (Engine::Mode::record);
    engine.seek (0);
    engine.play();
    play (engine, t, 96000 + 1000);
    check (engine.currentBar().number == 1 && engine.currentBar().loops[drumPart] == 0, "recording counts the bars while the chosen loops play");
}

void testShapes()
{
    for (int i = 0; i < numShapes; ++i)
    {
        const auto song = makeSong (i);
        const auto phrases = phrasesOf (song);
        std::string text;
        for (const auto phrase : phrases)
            text += ".IUCDO"[static_cast<std::size_t> (phrase)];
        check (lengthOf (song) >= 19 * barsInPhrase && text.find ('D') != std::string::npos && text.find ('C') != std::string::npos,
               "shape " + std::to_string (i) + ": " + text);
    }
    check (lengthOf (Settings::silence()) == 0 && phrasesOf (Settings::silence())[0] == Phrase::none, "an empty track has no length");
    for (int i = 0; i < static_cast<int> (templates.size()); ++i)
        for (int k = 0; k < i; ++k)
            check (! (makeTemplate (i) == makeTemplate (k)), "samples " + std::to_string (k) + " and " + std::to_string (i) + " differ");
    const auto blank = makeBlank().settings;
    check (blank.drumLoops == Settings {}.drumLoops && blank.noteLoops == Settings {}.noteLoops && lengthOf (blank.song) == 0 && blank.on == std::array { true, true, true, true },
           "a blank project is empty, with every part ready to be heard");
    Settings s, t;
    surprise (s, bassPart, 1, 5);
    surprise (t, bassPart, 1, 6);
    check (! (s == t) && s.noteLoops[bassPart][0] == NoteLoop {}, "a surprise is new each time, and only changes its own loop");
}

void testLevels()
{
    for (int index = 0; index < static_cast<int> (templates.size()); ++index)
        for (int loop = 0; loop < numLoops; ++loop)
        {
            auto p = everything (index);
            p.settings.loop.fill (loop);
            Engine engine;
            engine.prepare (48000.0);
            engine.set (p);
            engine.play();
            Sound s;
            play (engine, s, 48000 * 6);
            double sum = 0.0;
            for (const auto x : s.left)
                sum += static_cast<double> (x) * static_cast<double> (x);
            const auto db = 10.0 * std::log10 (sum / static_cast<double> (s.left.size()));
            std::printf ("     %s, loop %d: peak %.2f, average %.1f dB, drums %.2f, bass %.2f, lead %.2f, sampler %.2f\n", templates[static_cast<std::size_t> (index)].name, loop,
                         static_cast<double> (s.peak()), db, static_cast<double> (engine.takePeak (drumPart)), static_cast<double> (engine.takePeak (bassPart)),
                         static_cast<double> (engine.takePeak (leadPart)), static_cast<double> (engine.takePeak (samplerPart)));
            check (s.isFinite() && s.peak() > 0.4f && db > -20.0 && db < -9.0, "is at a sensible level");
        }
}

//==============================================================================
/** What the soundcard would get, as a song to find the beats of. The first beat is at `silence`. */
Sample songOf (const Project& project, int bars, double rate, int silence)
{
    Engine engine;
    engine.prepare (rate);
    engine.set (project);
    engine.setMode (Engine::Mode::song);
    engine.play();
    Sound s;
    play (engine, s, engine.latency());
    s = {};
    play (engine, s, static_cast<int> (bars * 240.0 / static_cast<double> (project.settings.bpm) * rate));
    Sample song;
    song.rate = rate;
    song.left.assign (static_cast<std::size_t> (silence), 0.0f);
    song.right = song.left;
    song.left.insert (song.left.end(), s.left.begin(), s.left.end());
    song.right.insert (song.right.end(), s.right.begin(), s.right.end());
    return song;
}

void testTempos()
{
    for (int index = 0; index < static_cast<int> (templates.size()); ++index)
    {
        auto p = makeTemplate (index);
        const auto bpm = 117.3f + 3.1f * static_cast<float> (index);
        p.settings.bpm = bpm;
        const auto rate = index % 2 == 0 ? 44100.0 : 48000.0;
        const auto silence = 3000 + 5000 * index;
        const auto song = songOf (p, 64, rate, silence);
        const auto beats = findBeats (song);
        const auto each = 60.0 * rate / static_cast<double> (bpm);
        auto worst = 0.0;
        for (const auto b : beats.at)
            worst = std::max (worst, std::abs ((b - silence) / each - std::round ((b - silence) / each)) * each / rate);
        const auto firstBar = beats.at.size() > 4 ? static_cast<int> (std::lround ((beats.at[static_cast<std::size_t> (beats.firstOfBar)] - silence) / each)) : 1;
        check (std::abs (beats.bpm (rate) - static_cast<double> (bpm)) < 0.03 && worst < 0.012 && beats.isSteady,
               std::string (templates[static_cast<std::size_t> (index)].name) + ": " + std::to_string (beats.bpm (rate)) + " for " + std::to_string (bpm) + " BPM, at most " + std::to_string (1000.0 * worst) + " ms off");
        check (firstBar % 4 == 0, "and the bars begin where they should");
    }
}

void testBeats()
{
    // A drummer who speeds up from 112 to 122
    Sample live;
    live.rate = 44100.0;
    live.left.assign (static_cast<std::size_t> (90.0 * live.rate), 0.0f);
    std::vector<double> played;
    const auto drum = makeDrum (kit909, kick), clapping = makeDrum (kit909, clap);
    for (auto at = 0.4 * live.rate; at < 88.0 * live.rate; at += 60.0 * live.rate / (112.0 + 10.0 * at / static_cast<double> (live.left.size())))
    {
        const auto& sound = played.size() % 2 == 0 ? drum->left : clapping->left;
        for (std::size_t i = 0; i < sound.size() && static_cast<std::size_t> (at) + i < live.left.size(); ++i)
            live.left[static_cast<std::size_t> (at) + i] += 0.6f * sound[i];
        played.push_back (at);
    }
    const auto beats = findBeats (live);
    auto close = 0;
    for (const auto at : played)
        close += std::any_of (beats.at.begin(), beats.at.end(), [&] (double b) { return std::abs (b - at) < 0.02 * live.rate; }) ? 1 : 0;
    check (! beats.isSteady && close > static_cast<int> (0.95 * static_cast<double> (played.size())) && beats.at.size() < played.size() + 6,
           "it follows a drummer who speeds up: " + std::to_string (close) + " of " + std::to_string (played.size()) + " beats");

    // A loop from a sample pack, to the sample
    auto ready = songOf (makeTemplate (0), 60, 44100.0, 0);
    const auto bar = 240.0 / 124.0 * ready.rate;
    const auto from = static_cast<std::ptrdiff_t> (40 * bar), to = static_cast<std::ptrdiff_t> (42 * bar);
    ready.left = { ready.left.begin() + from, ready.left.begin() + to };
    ready.right = { ready.right.begin() + from, ready.right.begin() + to };
    const auto whole = findBeats (ready);
    check (whole.at.size() == 9 && whole.at.front() < 1.0 && std::abs (whole.at.back() - static_cast<double> (ready.left.size())) < 1.0, "a file that's a loop already is taken from end to end: " + std::to_string (whole.at.size()) + " beats from " + std::to_string (whole.at.empty() ? -1.0 : whole.at.front()) + " at " + std::to_string (whole.bpm (ready.rate)) + " BPM");

    Sample nothing;
    check (findBeats (nothing).at.empty(), "an empty sound has no beats");
    nothing.left.assign (200000, 0.0f);
    check (findBeats (nothing).at.empty(), "nor has silence");
    check (findBeats (live, [] (float p) { return p < 0.3f; }).at.empty(), "it stops when it's told to");

    Beats b;
    for (int i = 0; i < 17; ++i)
        b.at.push_back (100.0 * i);
    b.halve (5);
    check (b.at.size() == 8 && std::abs (b.at[2] - 500.0) < 0.1 && b.firstOfBar == 2, "half as many beats, with the chosen one among them");
    b.divide();
    check (b.at.size() == 15 && std::abs (b.at[4] - 500.0) < 0.1 && b.firstOfBar == 0, "and twice as many");
}

/** Bars at 120 BPM and 44.1 kHz, with a click on every beat, louder on the first of each bar, over a quiet tone. */
Sample clickSong (int bars, bool hasTone)
{
    Sample s;
    s.rate = 44100.0;
    s.left.assign (static_cast<std::size_t> (bars) * 88200 + 10000, 0.0f);
    for (std::size_t i = 0; hasTone && i < s.left.size(); ++i)
        s.left[i] = 0.1f * static_cast<float> (std::sin (2.0 * pi * 220.0 * static_cast<double> (i) / s.rate));
    for (int beat = 0; beat < 4 * bars; ++beat)
        for (std::size_t i = 0; i < 60; ++i)
            s.left[4000 + static_cast<std::size_t> (beat) * 22050 + i] += (beat % 4 == 0 ? 0.8f : 0.4f) * (i % 6 < 3 ? 1.0f : -1.0f);
    return s;
}

std::vector<double> clickBeats (int bars)
{
    std::vector<double> beats;
    for (int beat = 0; beat <= 4 * bars; ++beat)
        beats.push_back (4000.0 + 22050.0 * beat);
    return beats;
}

/** When something louder than the tone begins. */
std::vector<int> hitsIn (const std::vector<float>& x, float loud)
{
    std::vector<int> found;
    for (std::size_t i = 0; i < x.size(); ++i)
        if (std::abs (x[i]) > loud)
        {
            if (found.empty() || static_cast<int> (i) > found.back() + 1500)
                found.push_back (static_cast<int> (i));
        }
    return found;
}

void testStretch()
{
    const auto loop = cutLoop (clickSong (4, true), clickBeats (4), 4, 8);
    check (loop != nullptr && loop->numBeats() == 8 && loop->onsets.size() == 8, "two bars are cut out, with a hit on each beat");
    for (const auto bpm : { 90.0, 118.0, 120.0, 123.0, 150.0 })
        for (const auto semitones : { 0.0f, 7.0f })
        {
            LoopVoice voice;
            voice.start (loop, { 1.0f, semitones }, 48000.0);
            std::vector<float> out;
            for (int i = 0; i < 48000 * 119 / 10; ++i)
                out.push_back (voice.next (bpm / 60.0 / 48000.0).left);
            const auto each = 60.0 * 48000.0 / bpm;
            const auto hits = hitsIn (out, 0.25f);
            auto worst = 0.0;
            for (std::size_t i = 0; i < hits.size(); ++i)
                worst = std::max (worst, std::abs (hits[i] - each * static_cast<double> (i)));
            const auto wanted = static_cast<std::size_t> (std::ceil (static_cast<double> (out.size()) / each));
            const auto hz = strongest (out, 48000.0, static_cast<std::size_t> (each * 0.1), static_cast<std::size_t> (each * 0.85), 150.0, 450.0), right = 220.0 * std::exp2 (static_cast<double> (semitones) / 12.0);
            check (hits.size() == wanted && worst < 100.0 && std::abs (hz / right - 1.0) < 0.02,
                   std::to_string (static_cast<int> (bpm)) + " BPM, " + std::to_string (static_cast<int> (semitones)) + " semitones up: " + std::to_string (hits.size()) + " hits of " + std::to_string (wanted) + ", at most "
                       + std::to_string (worst / 48.0) + " ms off, and the tone at " + std::to_string (hz) + " Hz");
            // The tone has no gaps or bumps in it
            auto low = 1.0f, high = 0.0f;
            for (std::size_t i = 0; i + 480 < out.size(); i += 480)
            {
                const auto beat = static_cast<double> (i) / each;
                if (beat - std::floor (beat) > 0.05 && beat - std::floor (beat) < 0.9)
                {
                    const auto top = *std::max_element (out.begin() + static_cast<std::ptrdiff_t> (i), out.begin() + static_cast<std::ptrdiff_t> (i) + 480);
                    low = std::min (low, top);
                    high = std::max (high, top);
                }
            }
            check (low > 0.08f && high < 0.115f, "with an even tone: " + std::to_string (low) + " to " + std::to_string (high));
        }

    // A song that's stretched has no more hits than it had
    auto p = makeTemplate (0);
    const auto song = songOf (p, 60, 44100.0, 0);
    std::vector<double> beats;
    for (int i = 0; i <= 230; ++i)
        beats.push_back (std::round (60.0 / 124.0 * 44100.0 * i));
    const auto four = cutLoop (song, beats, 160, 16);
    LoopVoice same;
    same.start (four, {}, 44100.0);
    auto difference = 0.0f;
    for (std::size_t i = 0; i < static_cast<std::size_t> (15.9 * 60.0 / 124.0 * 44100.0); ++i)
    {
        const auto x = same.next (124.0 / 60.0 / 44100.0).left;
        if (i > 500)
            difference = std::max (difference, std::abs (x - song.left[static_cast<std::size_t> (beats[160]) + i]));
    }
    check (difference < 0.02f, "at its own tempo a loop comes out as it was: " + std::to_string (difference) + " off");

    auto broken = clickSong (1, false);
    check (! makeLoop (broken, { 0.0, 1.0 }) && ! makeLoop (broken, { 0.0, 1.0e9 }) && ! makeLoop (broken, { 20000.0, 0.0 }) && ! makeLoop (broken, { 0.0, std::nan ("") }) && ! broken.isLoop(), "beats that make no sense are refused");
}

void testClips()
{
    Project p;
    p.samplerSound = cutLoop (clickSong (6, false), clickBeats (6), 4, 16); // four bars
    p.settings.on = { false, false, false, true };
    p.settings.pump = 0.0f;
    p.settings.swing = 0.5f;
    p.settings.bpm = 125.0f; // 23040 samples a beat, and 92160 a bar
    p.settings.noteLoops[samplerPart][0][0].note = 0;
    constexpr int bar = 92160;
    const auto run = [] (Engine& engine, int samples) { Sound s; play (engine, s, samples); return s; };
    const auto areAt = [] (const std::vector<int>& hits, std::vector<int> beats, int offset)
    {
        auto same = hits.size() == beats.size();
        for (std::size_t i = 0; same && i < hits.size(); ++i)
            same = std::abs (hits[i] - offset - 23040 * beats[i]) < 150;
        return same;
    };
    {
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.play();
        const auto s = run (engine, 6 * bar);
        std::vector<int> all;
        for (int i = 0; i < 24; ++i)
            all.push_back (i);
        check (areAt (hitsIn (s.left, 0.05f), all, engine.latency()), "one lit step plays all four bars, in time with the project");
        engine.stop();
        run (engine, 4800);
        check (run (engine, bar).peak() < 1.0e-3f, "and stops with it");

        p.settings.noteLoops[samplerPart][0] = {};
        p.settings.noteLoops[samplerPart][0][8].note = 0;
        engine.set (p);
        engine.play();
        check (areAt (hitsIn (run (engine, 2 * bar).left, 0.05f), { 2, 3, 6, 7 }, engine.latency()), "a step in the middle plays from there to the end of the bar");
        engine.finish();
        run (engine, 4800);
        check (run (engine, bar).peak() < 1.0e-3f, "it ends when the rest rings out");

        // Slower, faster, and back, while it plays
        p.settings.noteLoops[samplerPart][0] = {};
        p.settings.noteLoops[samplerPart][0][0].note = 0;
        engine.set (p);
        engine.play();
        for (const auto bpm : { 100.0f, 140.0f, 90.0f, 125.0f })
        {
            run (engine, 30011);
            p.settings.bpm = bpm;
            engine.set (p);
        }
        while (engine.currentStep() != 15)
            run (engine, 64);
        while (engine.currentStep() != 0)
            run (engine, 16);
        const auto hits = hitsIn (run (engine, bar - 2000).left, 0.05f);
        check (hits.size() == 4 && std::abs (hits[1] - hits[0] - 23040) < 100 && std::abs (hits[0] - engine.latency()) < 150, "it keeps to a tempo that changes");
        engine.stop();
        run (engine, 4800);
    }
    {
        p.settings.sampler.chops = true;
        p.settings.noteLoops[samplerPart][0] = {};
        p.settings.noteLoops[samplerPart][0][0].note = 7;
        p.settings.noteLoops[samplerPart][0][8].note = 2;
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.play();
        check (areAt (hitsIn (run (engine, bar).left, 0.05f), { 0, 1, 2, 3 }, engine.latency()), "chops of a loop are in time as well");
        p.settings.sampler.chops = false;
    }
    {
        // The third bar of the track is the third of the loop, also when it starts there. Only bars begin with a loud click.
        p.settings.song[samplerPart][0] = p.settings.song[samplerPart][1] = p.settings.song[samplerPart][2] = 0;
        p.settings.noteLoops[samplerPart][0] = {};
        p.settings.noteLoops[samplerPart][0][0].note = 0;
        auto tones = std::make_shared<Sample> (*p.samplerSound);
        for (std::size_t i = 0; i < tones->left.size(); ++i)
            tones->left[i] = 0.3f * static_cast<float> (std::sin (2.0 * pi * 200.0 * (1.0 + std::floor (std::max (0.0, static_cast<double> (i) - tones->beats[0]) / 88200.0)) * static_cast<double> (i) / 44100.0));
        const auto beats = tones->beats;
        makeLoop (*tones, beats);
        p.samplerSound = tones;
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.setMode (Engine::Mode::song);
        engine.seek (2);
        run (engine, 256);
        engine.play();
        const auto s = run (engine, 2 * bar);
        const auto hz = strongest (s.left, 48000.0, 20000, 20000, 150.0, 900.0);
        check (std::abs (hz - 600.0) < 10.0, "a track that starts in the third bar has the third bar of the loop: " + std::to_string (hz) + " Hz");
        check (s.peak (bar + 10000) < 1.0e-3f, "and it's quiet after the end");
    }
    {
        Engine engine;
        engine.prepare (48000.0);
        engine.set (p);
        engine.preview (cutLoop (clickSong (2, false), clickBeats (2), 0, 4));
        check (hitsIn (run (engine, 2 * bar).left, 0.05f).size() == 8, "a loop can be heard before it's used, round and round");
        engine.play();
        run (engine, bar + 40000);
        engine.preview (cutSound (clickSong (2, false), 4000.0, 9000.0));
        check (hitsIn (run (engine, bar).left, 0.05f).size() == 1, "and a sound, once");
        engine.preview (nullptr);
        check (run (engine, 2 * bar).peak (bar) > 0.05f, "and then the sampler is back");
    }
}
} // namespace

int main (int argc, char* argv[])
{
    // Without a name they all run. CMake runs each by its own, side by side.
    const std::pair<const char*, void (*)()> tests[] = {
        { "kits", testKits }, { "timing", testTiming }, { "blocks", testBlockSizes }, { "loops", testLoopsWaitForTheBar }, { "bass", testBass }, { "waves", testWaves }, { "envelope", testEnvelope }, { "stages", testStages }, { "pitch", testDrumPitch },
        { "extremes", testExtremes }, { "tone", testTone }, { "samples", testSamples }, { "lead", testLead }, { "chops", testSamplerChops },
        { "echo", testEchoFollowsTheTempo }, { "song", testSong }, { "shapes", testShapes }, { "levels", testLevels },
        { "tempos", testTempos }, { "beats", testBeats }, { "stretch", testStretch }, { "clips", testClips }
    };
    int found = 0;
    for (const auto& [name, test] : tests)
        if (argc < 2 || std::string (argv[1]) == name)
        {
            test();
            ++found;
        }
    check (found > 0, "there are tests to run");
    std::printf (failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
