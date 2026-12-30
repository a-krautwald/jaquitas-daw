#pragma once

#include "Space.h"

#include <utility>

namespace house
{
/** The loudness of a note over time. With no sustain it's a plain pluck that fades by itself, like a string.
    Sustain keeps some of it for as long as the note is held, and release is how that part fades afterwards. */
class Envelope
{
public:
    static double attackSeconds (float knob)  { return 1.5 * std::pow (static_cast<double> (knob), 3.0); }
    static double releaseSeconds (float knob) { return 0.01 + 1.2 * static_cast<double> (knob) * static_cast<double> (knob); }

    void setRate (double newRate)
    {
        rate = newRate;
        smoothing = 1.0 - std::exp (-1.0 / (0.01 * rate));
    }

    /** A decay of 1 holds the pluck at the top. */
    void set (float attackKnob, double decayPerSample, float sustainKnob, float releaseKnob)
    {
        const auto attack = attackSeconds (attackKnob);
        rise = attack < 0.0005 ? 1.0 : 1.0 / (attack * rate);
        decay = decayPerSample;
        wantedSustain = static_cast<double> (sustainKnob);
        release = std::exp (-1.0 / (releaseSeconds (releaseKnob) * rate));
        if (! isRunning)
            sustain = wantedSustain;
    }

    /** The attack always gets to the end. The note is held for this many samples after it. */
    void start (double newPeak, int samplesHeld)
    {
        peak = pluck = held = newPeak;
        risen = 0.0;
        hold = samplesHeld;
        isRunning = true;
    }

    /** Goes on with the same note, at least this loud. */
    void carryOn (double atLeast, int samplesHeld)
    {
        pluck = std::max (pluck, atLeast);
        held = std::max (held, atLeast);
        hold = samplesHeld;
    }

    /** Takes the pluck down in a straight line. */
    void fadePluck (double by) { pluck = std::max (0.0, pluck - by); }
    void stop() { isRunning = false; }
    bool isRising() const { return risen < 1.0; }

    double next()
    {
        if (! isRunning)
            return 0.0;
        sustain += smoothing * (wantedSustain - sustain);
        if (risen < 1.0)
        {
            risen = std::min (1.0, risen + rise);
            if (risen < 1.0)
                return peak * risen;
        }
        pluck *= decay;
        if (hold > 0)
            --hold;
        else
            held *= release;
        return (1.0 - sustain) * pluck + sustain * held;
    }

private:
    double rate = 48000.0, smoothing = 1.0, rise = 1.0, decay = 1.0, release = 0.0, sustain = 0.0, wantedSustain = 0.0;
    double peak = 0.0, pluck = 0.0, held = 0.0, risen = 1.0;
    int hold = 0;
    bool isRunning = false;
};

/** Warm at first, then rough. Works with the area under the curve, which keeps out most of the harsh digital tones that bending a wave adds. */
class Drive
{
public:
    /** A wave of this height stays about as loud. */
    void prepare (double ordinaryHeight)
    {
        ordinary = ordinaryHeight;
        last.fill (0.0);
    }

    float process (float input, float amount, std::size_t side)
    {
        const auto gain = 1.0 + 8.4 / ordinary * static_cast<double> (amount) * static_cast<double> (amount);
        const auto x = gain * static_cast<double> (input), before = std::exchange (last[side], x);
        if (amount < 0.001f)
            return input;
        const auto step = x - before;
        const auto bent = std::abs (step) > 1.0e-4 ? (area (x) - area (before)) / step : std::tanh (0.5 * (x + before));
        const auto shaped = bent * ordinary / std::tanh (gain * ordinary);
        const auto mix = std::min (1.0, 8.0 * static_cast<double> (amount));
        return static_cast<float> (static_cast<double> (input) + mix * (shaped - static_cast<double> (input)));
    }

private:
    static double area (double x) { return std::abs (x) + std::log1p (std::exp (-2.0 * std::abs (x))); }
    std::array<double, 2> last {};
    double ordinary = 0.35;
};

/** Two copies that drift slowly in and out of tune, one to each side. */
class Chorus
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        for (auto& l : lines)
            l.prepare (static_cast<int> (0.012 * rate));
        for (auto& f : lows)
            f.set (160.0, rate); // the bottom stays in the middle
        reset();
    }

    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& f : lows) f.reset();
        phase = 0.0;
    }

    Stereo process (Stereo in, float amount)
    {
        lines[0].push (lows[0].highPass (in.left));
        lines[1].push (lows[1].highPass (in.right));
        phase += 0.55 / rate;
        if (phase >= 1.0)
            phase -= 1.0;
        if (amount < 0.001f)
            return in;
        const auto swing = 0.0021 * rate * (4.0 * std::abs (phase - 0.5) - 1.0), middle = 0.0052 * rate;
        const auto level = 0.9f * amount;
        return { in.left + level * lines[0].read (static_cast<float> (middle + swing)), in.right + level * lines[1].read (static_cast<float> (middle - swing)) };
    }

private:
    double rate = 48000.0, phase = 0.0;
    std::array<DelayLine, 2> lines;
    std::array<OnePole, 2> lows;
};

/** The effects that belong to a synth, before its channel in the mixer. */
class Stages
{
public:
    void prepare (double rate, double ordinaryHeight)
    {
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.02 * rate)));
        chorus.prepare (rate);
        drive.prepare (ordinaryHeight);
    }

    Stereo process (Stereo in, float wantedDrive, float wantedChorus)
    {
        driven += smoothing * (wantedDrive - driven);
        spread += smoothing * (wantedChorus - spread);
        return chorus.process ({ drive.process (in.left, driven, 0), drive.process (in.right, driven, 1) }, spread);
    }

private:
    Drive drive;
    Chorus chorus;
    float smoothing = 1.0f, driven = 0.0f, spread = 0.0f;
};
} // namespace house
