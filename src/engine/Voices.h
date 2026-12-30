#pragma once

#include "Project.h"
#include "Space.h"

namespace house
{
/** Which part of a sample to play, and how high. */
struct Playback
{
    float velocity = 1.0f, semitones = 0.0f, length = 1.0f;
    float from = 0.0f, to = 1.0f; // as parts of the whole
};

/** Plays a sample once, at any pitch. */
class SampleVoice
{
public:
    void start (SamplePtr sound, const Playback& p, double outputRate)
    {
        sample = std::move (sound);
        if (sample == nullptr || sample->left.empty())
            return stop();
        const auto size = static_cast<double> (sample->left.size());
        position = std::floor (static_cast<double> (p.from) * size);
        step = std::exp2 (static_cast<double> (p.semitones) / 12.0) * sample->rate / outputRate;
        // Ends a little early when it stops in the middle of the sound, to leave time for the fade.
        end = p.to >= 1.0f ? 2.0 * size : static_cast<double> (p.to) * size - 0.004 * outputRate * step;
        gain = p.velocity;
        level = 1.0f;
        opening = p.from > 0.0f ? 0.0f : 1.0f;
        openingStep = static_cast<float> (1.0 / (0.001 * outputRate));
        // Fully open, the sound plays as it is. Below that it's made to fade out sooner.
        decay = p.length >= 0.995f ? 1.0f : static_cast<float> (std::exp (-1.0 / ((0.015 + 1.2 * static_cast<double> (p.length * p.length)) * outputRate)));
        fade = 1.0f;
        fadeStep = 0.0f;
        rate = outputRate;
        active = true;
    }

    /** Fades out over a few milliseconds, which is too fast to hear and slow enough not to click. */
    void release()
    {
        if (fadeStep <= 0.0f)
            fadeStep = static_cast<float> (1.0 / (0.004 * rate));
    }

    void stop() { active = false; }
    bool isActive() const { return active; }

    Stereo next()
    {
        if (! active)
            return {};
        const auto index = static_cast<std::size_t> (position);
        if (index >= sample->left.size() || fade <= 0.0f || level < 1.0e-5f)
        {
            active = false;
            return {};
        }
        const auto fraction = static_cast<float> (position - static_cast<double> (index));
        const auto volume = gain * level * fade * opening;
        const auto left = volume * read (sample->left, index, fraction);
        const auto right = sample->right.empty() ? left : volume * read (sample->right, index, fraction);
        position += step;
        level *= decay;
        fade -= fadeStep;
        opening = std::min (1.0f, opening + openingStep);
        if (position >= end)
            release();
        return { left, right };
    }

private:
    /** A smooth curve through the four samples around the position. */
    static float read (const std::vector<float>& sound, std::size_t index, float t)
    {
        const auto at = [&sound] (std::size_t i) { return i < sound.size() ? sound[i] : 0.0f; };
        const auto a = index > 0 ? sound[index - 1] : 0.0f, b = at (index), c = at (index + 1), d = at (index + 2);
        return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
    }

    SamplePtr sample; // the engine keeps another reference, so letting go of this one never frees memory
    double position = 0.0, step = 1.0, end = 0.0, rate = 48000.0;
    float gain = 0.0f, opening = 1.0f, openingStep = 1.0f, level = 0.0f, decay = 1.0f, fade = 0.0f, fadeStep = 0.0f;
    bool active = false;
};

/** Two voices, so that the last sound can fade out while the next has started. */
class Voices
{
public:
    void play (SamplePtr sound, const Playback& p, double rate)
    {
        release();
        latest = 1 - latest;
        voices[latest].start (std::move (sound), p, rate);
    }

    void release()
    {
        for (auto& v : voices)
            v.release();
    }

    void stop()
    {
        for (auto& v : voices)
            v.stop();
    }

    Stereo next()
    {
        const auto a = voices[0].next(), b = voices[1].next();
        return { a.left + b.left, a.right + b.right };
    }

private:
    std::array<SampleVoice, 2> voices;
    std::size_t latest = 0;
};

/** Rounds off the jump in a wave, which would otherwise add harsh digital tones. */
inline double corner (double phase, double step)
{
    if (phase < step)
    {
        const auto x = phase / step;
        return x + x - x * x - 1.0;
    }
    if (phase > 1.0 - step)
    {
        const auto x = (phase - 1.0) / step;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

inline double pitchOf (int midiNote) { return 440.0 * std::exp2 ((midiNote - 69) / 12.0); }

/** One note at a time through a resonant low-pass filter, in the manner of the small silver box behind acid house. */
class Bass
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.0025 * rate)));
        knobSmoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * rate)));
        reset();
    }

    void reset()
    {
        filter.fill (0.0);
        phase = 0.25;
        amp = ampTarget = sweep = 0.0f;
        blocker.set (12.0, rate);
        blocker.reset();
        isPlaying = false;
    }

    void set (const BassSound& s)
    {
        sound = s;
        ampDecay = static_cast<float> (std::exp (-1.0 / ((0.05 + 0.75 * s.length * s.length) * rate)));
        sweepDecay = static_cast<float> (std::exp (-1.0 / ((0.04 + 0.3 * s.length) * rate)));
        if (! isPlaying)
        {
            brightness = s.brightness;
            squelch = s.squelch;
        }
    }

    void play (const NoteStep& step)
    {
        const auto hz = pitchOf (lowestNote + scale[static_cast<std::size_t> (step.note)]);
        const auto glides = step.slide && isPlaying && ampTarget > 0.02f;
        targetStep = hz / rate;
        glide = glides ? 1.0 - std::exp (-1.0 / (0.028 * rate)) : 1.0;
        accent = step.accent;
        if (glides)
            ampTarget = std::max (ampTarget, 0.7f);
        else
        {
            ampTarget = step.accent ? 1.0f : 0.75f;
            sweep = step.accent ? 1.35f : 1.0f;
        }
        isPlaying = true;
    }

    void release() { isPlaying = false; }

    float next()
    {
        ampTarget *= isPlaying ? ampDecay : 0.0f;
        amp += smoothing * (ampTarget - amp);
        sweep *= sweepDecay;
        phaseStep += glide * (targetStep - phaseStep);
        brightness += knobSmoothing * (sound.brightness - brightness);
        squelch += knobSmoothing * (sound.squelch - squelch);
        if (amp < 1.0e-6f && ampTarget < 1.0e-6f)
            return 0.0f;

        phase += phaseStep;
        if (phase >= 1.0)
            phase -= 1.0;
        double wave = 0.0;
        if (sound.wave == 1)
            wave = 0.8 * (2.0 * phase - 1.0 - corner (phase, phaseStep));
        else
        {
            const auto half = phase < 0.5 ? phase + 0.5 : phase - 0.5;
            wave = 0.42 * ((phase < 0.5 ? 1.0 : -1.0) + corner (phase, phaseStep) - corner (half, phaseStep)) + 0.55 * std::sin (2.0 * pi * phase);
        }

        const auto resonance = std::min (3.75, 3.6 * static_cast<double> (squelch) + (accent ? 0.3 * static_cast<double> (squelch) : 0.0));
        const auto octaves = 7.0 * static_cast<double> (brightness) + 5.0 * static_cast<double> (sound.bite * sweep);
        const auto cutoff = std::min (65.0 * std::exp2 (octaves), std::min (12000.0, 0.4 * rate));
        return 0.95f * amp * blocker.highPass (static_cast<float> (lowPass (wave, cutoff, resonance)));
    }

private:
    /** Four gentle filters in a row with feedback around them. Solved without a delay in the loop, so it stays in tune. */
    double lowPass (double x, double hz, double k)
    {
        const auto g = std::tan (pi * hz / rate), a = g / (1.0 + g);
        const auto held = (((filter[0] * a + filter[1]) * a + filter[2]) * a + filter[3]) / (1.0 + g);
        auto y = std::tanh ((x * (1.0 + 0.55 * k) - k * held) / (1.0 + k * a * a * a * a));
        for (auto& z : filter)
        {
            const auto v = (y - z) * a;
            y = v + z;
            z = y + v;
        }
        return y;
    }

    BassSound sound;
    std::array<double, 4> filter {};
    OnePole blocker;
    double rate = 48000.0, phase = 0.0, phaseStep = 0.001, targetStep = 0.001, glide = 1.0;
    float amp = 0.0f, ampTarget = 0.0f, ampDecay = 0.0f, sweep = 0.0f, sweepDecay = 0.0f, smoothing = 1.0f, knobSmoothing = 1.0f;
    float brightness = 0.0f, squelch = 0.0f;
    bool accent = false, isPlaying = false;
};

/** Chords or single notes, for stabs, organ and keys. */
class Lead
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        reset();
    }

    void reset()
    {
        for (auto& c : chords)
            c.isActive = false;
    }

    void set (const LeadSound& s) { sound = s; }

    void play (const NoteStep& step)
    {
        release();
        latest = (latest + 1) % chords.size();
        auto& c = chords[latest];
        c = {};
        c.isActive = true;
        c.wave = sound.wave;
        c.size = sound.chords ? 4 : 1;
        for (std::size_t i = 0; i < c.size; ++i)
        {
            const auto degree = step.note + 2 * static_cast<int> (i); // every other note of the scale makes a chord
            const auto midi = lowestNote + (sound.chords ? 24 : 36) + scale[static_cast<std::size_t> (degree % 7)] + 12 * (degree / 7);
            c.notes[i].step = pitchOf (midi) / rate;
            c.notes[i].phase = 0.21 * static_cast<double> (i);
            c.notes[i].other = 0.5 + 0.13 * static_cast<double> (i);
        }
        c.gain = (step.accent ? 0.3f : 0.22f) * (sound.chords ? 1.0f : 1.7f);
        const auto length = 0.06 + 1.7 * static_cast<double> (sound.length * sound.length);
        c.decay = std::exp (-1.0 / (length * rate));
        c.hold = static_cast<int> (length * rate);
    }

    void release()
    {
        for (auto& c : chords)
            c.isReleased = true;
    }

    Stereo next()
    {
        Stereo out;
        for (auto& c : chords)
            if (c.isActive)
            {
                const auto s = render (c);
                out.left += s.left;
                out.right += s.right;
            }
        return out;
    }

private:
    struct Note
    {
        double step = 0.0, phase = 0.0, other = 0.0;
    };

    struct Chord
    {
        std::array<Note, 4> notes {};
        std::size_t size = 0;
        std::array<std::array<Biquad, 2>, 2> filters;
        double level = 1.0, decay = 0.0, attack = 0.0, fade = 1.0;
        float gain = 0.0f;
        int wave = 0, hold = 0, age = 0;
        bool isActive = false, isReleased = false;
    };

    Stereo render (Chord& c)
    {
        const auto tone = static_cast<double> (sound.tone);
        if (c.age % 16 == 0)
        {
            const auto sweep = c.wave == LeadSound::stab ? 2.4 * c.level : 0.8 * c.level;
            const auto hz = 350.0 * std::exp2 (4.2 * tone + sweep + (c.wave == LeadSound::stab ? 0.0 : 1.4));
            for (auto& side : c.filters)
            {
                side[0].lowPass (std::min (hz, 18000.0), rate, 0.54);
                side[1].lowPass (std::min (hz, 18000.0), rate, c.wave == LeadSound::stab ? 1.9 : 1.1);
            }
        }

        double left = 0.0, right = 0.0;
        for (std::size_t i = 0; i < c.size; ++i)
        {
            auto& n = c.notes[i];
            const auto detune = c.wave == LeadSound::stab ? 0.0035 : c.wave == LeadSound::keys ? 0.0011 : 0.0;
            const auto a = n.step * (1.0 + detune), b = n.step * (1.0 - detune);
            n.phase += a;
            n.other += b;
            n.phase -= std::floor (n.phase);
            n.other -= std::floor (n.other);
            if (c.wave == LeadSound::stab)
            {
                const auto x = 2.0 * n.phase - 1.0 - corner (n.phase, a), y = 2.0 * n.other - 1.0 - corner (n.other, b);
                left += 0.6 * x + 0.3 * y;
                right += 0.3 * x + 0.6 * y;
            }
            else if (c.wave == LeadSound::organ)
            {
                const auto w = 2.0 * pi * n.phase;
                const auto knock = std::exp (-c.age / (0.03 * rate));
                const auto x = 0.8 * std::sin (w) + 0.55 * std::sin (2.0 * w) + 0.35 * tone * std::sin (3.0 * w) + 0.3 * tone * std::sin (4.0 * w) + 0.5 * knock * std::sin (6.0 * w);
                left += x;
                right += x;
            }
            else
            {
                // One wave bends the other. It bends less as the note fades, just as a string gets duller.
                const auto bend = (0.6 + 2.2 * tone) * c.level;
                left += std::sin (2.0 * pi * n.phase + bend * std::sin (4.0 * pi * n.phase) + 0.35 * bend * std::sin (2.0 * pi * n.phase));
                right += std::sin (2.0 * pi * n.other + bend * std::sin (4.0 * pi * n.other) + 0.35 * bend * std::sin (2.0 * pi * n.other));
            }
        }

        ++c.age;
        c.attack = std::min (1.0, c.attack + 1.0 / (0.002 * rate));
        if (c.wave != LeadSound::organ)
            c.level *= c.decay;
        else if (c.age > c.hold)
            c.isReleased = true;
        if (c.isReleased)
            c.fade -= 1.0 / (0.012 * rate);
        if (c.fade <= 0.0 || c.level < 1.0e-5)
        {
            c.isActive = false;
            return {};
        }
        const auto volume = c.gain * static_cast<float> (c.level * c.attack * c.fade);
        const auto filtered = [&c] (std::size_t side, double x) { return c.filters[side][1].process (c.filters[side][0].process (static_cast<float> (x))); };
        return { volume * filtered (0, left), volume * filtered (1, right) };
    }

    LeadSound sound;
    std::array<Chord, 3> chords;
    std::size_t latest = 0;
    double rate = 48000.0;
};

/** The tone knobs of a mixer channel, as on a DJ mixer: they can nearly remove a band, but only add a little. */
class Tone
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        smoothing = static_cast<float> (1.0 - std::exp (-interval / (0.015 * rate)));
        reset();
    }

    void reset()
    {
        for (auto& side : sides)
            for (auto* f : { &side.low, &side.mid, &side.high, &side.filter, &side.filter2 })
                f->reset();
        countdown = 0;
        isNew = true;
    }

    Stereo process (Stereo in, const Channel& wanted)
    {
        if (--countdown <= 0)
        {
            countdown = interval;
            update (wanted);
        }
        return { sides[0].process (in.left, wet), sides[1].process (in.right, wet) };
    }

private:
    static constexpr int interval = 32; // the knobs move in steps too small to hear

    struct Side
    {
        Biquad low, mid, high, filter, filter2;
        float process (float x, float wet)
        {
            const auto toned = high.process (mid.process (low.process (x)));
            return toned + wet * (filter2.process (filter.process (toned)) - toned);
        }
    };

    void update (const Channel& wanted)
    {
        auto next = now;
        const auto move = [this] (float& value, float target)
        {
            value = isNew || std::abs (target - value) < 1.0e-4f ? target : value + smoothing * (target - value);
        };
        move (next.low, wanted.low);
        move (next.mid, wanted.mid);
        move (next.high, wanted.high);
        move (next.filter, wanted.filter);
        const auto turn = 2.0f * next.filter - 1.0f;
        wet = std::clamp ((std::abs (turn) - 0.02f) / 0.05f, 0.0f, 1.0f);
        if (! isNew && next == now)
            return;
        isNew = false;
        now = next;
        const auto db = [] (float knob) { return static_cast<double> ((knob - 0.5f) * (knob < 0.5f ? 52.0f : 12.0f)); };
        for (auto& side : sides)
        {
            side.low.lowShelf (180.0, rate, db (now.low));
            side.mid.peak (1000.0, rate, 0.6, db (now.mid));
            side.high.highShelf (4200.0, rate, db (now.high));
            for (auto* f : { &side.filter, &side.filter2 })
            {
                const auto amount = static_cast<double> (std::abs (turn)), q = f == &side.filter ? 0.54 : 1.31 + 0.9 * amount;
                if (turn < 0.0f)
                    f->lowPass (20000.0 * std::pow (0.004, amount), rate, q);
                else
                    f->highPass (20.0 * std::pow (400.0, amount), rate, q);
            }
        }
    }

    std::array<Side, 2> sides;
    Channel now;
    double rate = 48000.0;
    float smoothing = 1.0f, wet = 0.0f;
    int countdown = 0;
    bool isNew = true;
};

/** Keeps the sound from going over the top. It looks a moment ahead, so it can turn down before a peak and not after. */
class Limiter
{
public:
    static constexpr float ceiling = 0.89f; // -1 dB, as streaming services like it

    void prepare (double rate)
    {
        length = std::clamp (static_cast<int> (0.0015 * rate), 8, maxLength);
        recovery = static_cast<float> (1.0 - std::exp (-1.0 / (0.08 * rate)));
        reset();
    }

    void reset()
    {
        delay.fill ({});
        wanted.fill (1.0f);
        smooth.fill (1.0f);
        sum = length;
        held = 1.0f;
        position = 0;
        sincePeak = length;
    }

    int latency() const { return length - 1; }

    Stereo process (Stereo in)
    {
        const auto peak = std::max (std::abs (in.left), std::abs (in.right));
        const auto p = static_cast<std::size_t> (position);
        wanted[p] = peak > ceiling ? ceiling / peak : 1.0f;
        sincePeak = peak > ceiling ? 0 : std::min (sincePeak + 1, length);
        auto lowest = 1.0f;
        for (int i = 0; sincePeak < length && i < length; ++i)
            lowest = std::min (lowest, wanted[static_cast<std::size_t> (i)]);
        held = std::min (lowest, held + recovery * (lowest - held));

        // The average over the same stretch reaches the lowest value exactly when the peak comes out.
        sum += static_cast<double> (held) - static_cast<double> (smooth[p]);
        smooth[p] = held;
        delay[p] = in;
        position = position + 1 == length ? 0 : position + 1;
        const auto out = delay[static_cast<std::size_t> (position)];
        const auto gain = static_cast<float> (sum / length);
        return { std::clamp (out.left * gain, -ceiling, ceiling), std::clamp (out.right * gain, -ceiling, ceiling) };
    }

private:
    static constexpr int maxLength = 512;
    std::array<Stereo, maxLength> delay {};
    std::array<float, maxLength> wanted {}, smooth {};
    double sum = 1.0;
    float recovery = 1.0f, held = 1.0f;
    int length = 8, position = 0, sincePeak = 8;
};
} // namespace house
