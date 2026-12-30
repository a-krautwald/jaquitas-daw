#pragma once

#include "Filters.h"

#include <vector>

// The delay line, echo and reverb come from Guitar Rack (github.com/a-krautwald/guitar-rack).
namespace house
{
struct Stereo
{
    float left = 0.0f, right = 0.0f;
};

/** A delay line that can be read between samples. */
class DelayLine
{
public:
    void prepare (int longest)
    {
        std::size_t size = 1;
        while (size < static_cast<std::size_t> (longest) + 4)
            size *= 2;
        data.assign (size, 0.0f);
        mask = size - 1;
        position = 0;
    }

    void reset() { std::fill (data.begin(), data.end(), 0.0f); }

    void push (float x)
    {
        position = (position + 1) & mask;
        data[position] = x;
    }

    /** 0 is the sample just pushed. */
    float read (float samples) const
    {
        const auto whole = static_cast<std::size_t> (samples);
        const auto fraction = samples - static_cast<float> (whole);
        const auto a = data[(position - whole) & mask], b = data[(position - whole - 1) & mask];
        return a + fraction * (b - a);
    }

    float read (int samples) const { return data[(position - static_cast<std::size_t> (samples)) & mask]; }

private:
    std::vector<float> data { 0.0f, 0.0f };
    std::size_t mask = 1, position = 0;
};

/** Tape-style echo. Repeats get darker, and never run away. */
class Delay
{
public:
    static constexpr float longestMs = 1500.0f, longestSyncedMs = 4000.0f; // half a bar at 30 bpm

    void prepare (double newRate)
    {
        rate = newRate;
        for (auto& l : lines)
            l.prepare (static_cast<int> (0.001 * (longestSyncedMs + 20.0) * rate));
        glide = static_cast<float> (1.0 - std::exp (-1.0 / (0.15 * rate)));
        for (auto& f : lows)
            f.set (90.0, rate);
        reset();
    }

    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& f : lows) f.reset();
        for (auto& f : highs) f.reset();
        length = target;
    }

    void set (float ms, float repeatsKnob, float toneKnob)
    {
        target = static_cast<float> (0.001 * rate) * ms;
        repeats = 0.105f * repeatsKnob;
        for (auto& f : highs)
            f.set (900.0 * std::pow (10.0, 0.1 * static_cast<double> (toneKnob)), rate);
    }

    /** The echoes alone. The right side is a little late, which widens them. */
    Stereo process (Stereo in)
    {
        length += glide * (target - length); // the pitch bends as the time changes, as with tape
        wobble += 0.7 / rate;
        if (wobble >= 1.0)
            wobble -= 1.0;
        const auto drift = static_cast<float> (0.0004 * rate * (1.0 + std::sin (2.0 * pi * wobble)));

        const Stereo out { lines[0].read (length + drift), lines[1].read (length + drift + static_cast<float> (0.011 * rate)) };
        lines[0].push (in.left + feed (out.left, 0));
        lines[1].push (in.right + feed (out.right, 1));
        return out;
    }

private:
    float feed (float x, std::size_t side)
    {
        x = highs[side].lowPass (lows[side].highPass (x));
        return 0.8f * std::tanh (1.25f * repeats * x);
    }

    double rate = 44100.0, wobble = 0.0;
    std::array<DelayLine, 2> lines;
    std::array<OnePole, 2> lows, highs;
    float glide = 1.0f, target = 1000.0f, length = 1000.0f, repeats = 0.4f;
};

/** A slowly drifting room. A feedback delay network. */
class Reverb
{
public:
    void prepare (double newRate)
    {
        rate = newRate;
        // Lengths with no common factors, so that echoes don't line up into a ring.
        constexpr std::array<double, size> ms { 41.3, 46.9, 53.7, 59.3, 64.1, 70.7, 76.3, 83.9,
                                                90.1, 97.3, 103.7, 109.9, 118.3, 126.1, 133.7, 142.9 };
        for (std::size_t i = 0; i < size; ++i)
        {
            lengths[i] = static_cast<float> (0.001 * ms[i] * rate);
            lines[i].prepare (static_cast<int> (lengths[i] + 0.002 * rate));
            drift[i] = (0.11 + 0.023 * static_cast<double> (i)) / rate;
            phases[i] = 0.37 * static_cast<double> (i);
        }
        constexpr std::array<double, 4> diffuserMs { 4.7, 7.9, 12.3, 19.1 };
        for (std::size_t side = 0; side < 2; ++side)
            for (std::size_t i = 0; i < 4; ++i)
            {
                diffuserLengths[side][i] = static_cast<int> (0.001 * diffuserMs[i] * (side == 0 ? 1.0 : 1.13) * rate);
                diffusers[side][i].prepare (diffuserLengths[side][i]);
            }
        for (auto& f : lows)
            f.set (220.0, rate); // keeps the kick and bass out of it
        reset();
    }

    void reset()
    {
        for (auto& l : lines) l.reset();
        for (auto& side : diffusers)
            for (auto& l : side) l.reset();
        for (auto& f : dampers) f.reset();
        for (auto& f : lows) f.reset();
    }

    void set (float seconds, float toneKnob)
    {
        double average = 0.0;
        for (std::size_t i = 0; i < size; ++i)
        {
            decay[i] = static_cast<float> (std::pow (10.0, -3.0 * static_cast<double> (lengths[i]) / (rate * static_cast<double> (seconds))));
            average += static_cast<double> (decay[i]) / size;
        }
        for (auto& f : dampers)
            f.set (1200.0 * std::pow (10.0, 0.1 * static_cast<double> (toneKnob)), rate);
        // Long tails pile up, so they're turned down to stay about as loud as short ones.
        level = 1.5f * static_cast<float> (std::sqrt (1.0 - average * average));
    }

    /** The reverb alone. */
    Stereo process (Stereo in)
    {
        const Stereo x { diffuse (lows[0].highPass (in.left), 0), diffuse (lows[1].highPass (in.right), 1) };

        std::array<float, size> v;
        if (++tick >= 16) // the drift is slow enough to work out only now and then
        {
            tick = 0;
            for (std::size_t i = 0; i < size; ++i)
            {
                phases[i] += 16.0 * drift[i];
                if (phases[i] >= 1.0)
                    phases[i] -= std::floor (phases[i]);
                goal[i] = static_cast<float> (0.0004 * rate * (1.0 + std::sin (2.0 * pi * phases[i])));
            }
        }
        for (std::size_t i = 0; i < size; ++i)
        {
            offset[i] += 0.01f * (goal[i] - offset[i]);
            v[i] = decay[i] * dampers[i].lowPass (lines[i].read (lengths[i] + offset[i]));
        }

        Stereo out;
        for (std::size_t i = 0; i < size; i += 2)
        {
            const auto sign = (i / 2) % 2 == 0 ? 1.0f : -1.0f;
            out.left += sign * v[i];
            out.right += sign * v[i + 1];
        }

        // A Hadamard mix spreads every line into all the others without changing the energy.
        for (std::size_t half = 1; half < size; half *= 2)
            for (std::size_t i = 0; i < size; i += 2 * half)
                for (std::size_t j = i; j < i + half; ++j)
                {
                    const auto a = v[j], b = v[j + half];
                    v[j] = a + b;
                    v[j + half] = a - b;
                }
        for (std::size_t i = 0; i < size; ++i)
            lines[i].push (0.25f * v[i] + (i % 2 == 0 ? x.left : x.right));

        return { 0.55f * level * out.left, 0.55f * level * out.right };
    }

private:
    static constexpr std::size_t size = 16;

    float diffuse (float x, std::size_t side)
    {
        for (std::size_t i = 0; i < 4; ++i)
        {
            auto& line = diffusers[side][i];
            const auto old = line.read (diffuserLengths[side][i] - 1);
            const auto y = old - 0.65f * x;
            line.push (x + 0.65f * y);
            x = y;
        }
        return x;
    }

    double rate = 44100.0;
    std::array<DelayLine, size> lines;
    std::array<float, size> lengths {}, decay {}, offset {}, goal {};
    std::array<double, size> drift {}, phases {};
    std::array<OnePole, size> dampers;
    std::array<OnePole, 2> lows;
    std::array<std::array<DelayLine, 4>, 2> diffusers;
    std::array<std::array<int, 4>, 2> diffuserLengths {};
    float level = 1.0f;
    int tick = 0;
};
} // namespace house
