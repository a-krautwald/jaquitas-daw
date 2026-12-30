#pragma once

#include <algorithm>
#include <array>
#include <cmath>

// Biquad and OnePole come from Guitar Rack (github.com/a-krautwald/guitar-rack).
namespace house
{
constexpr double pi = 3.14159265358979323846;

/** The usual audio EQ cookbook filters. */
class Biquad
{
public:
    static constexpr double butterworth = 0.70710678;

    void lowPass (double hz, double rate, double q = butterworth)
    {
        const auto [c, alpha] = prepare (hz, rate, q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    void highPass (double hz, double rate, double q = butterworth)
    {
        const auto [c, alpha] = prepare (hz, rate, q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    void peak (double hz, double rate, double q, double db)
    {
        const auto [c, alpha] = prepare (hz, rate, q);
        const auto a = std::pow (10.0, db / 40.0);
        set (1 + alpha * a, -2 * c, 1 - alpha * a, 1 + alpha / a, -2 * c, 1 - alpha / a);
    }

    void lowShelf (double hz, double rate, double db)
    {
        const auto [c, alpha] = prepare (hz, rate, butterworth);
        const auto a = std::pow (10.0, db / 40.0), s = 2 * std::sqrt (a) * alpha;
        set (a * ((a + 1) - (a - 1) * c + s), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - s),
             (a + 1) + (a - 1) * c + s, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - s);
    }

    void highShelf (double hz, double rate, double db)
    {
        const auto [c, alpha] = prepare (hz, rate, butterworth);
        const auto a = std::pow (10.0, db / 40.0), s = 2 * std::sqrt (a) * alpha;
        set (a * ((a + 1) + (a - 1) * c + s), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - s),
             (a + 1) - (a - 1) * c + s, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - s);
    }

    void reset() { z1 = z2 = 0.0; }

    float process (float input)
    {
        const double x = input;
        const auto y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return static_cast<float> (y);
    }

private:
    static std::array<double, 2> prepare (double hz, double rate, double q)
    {
        const auto w = 2.0 * pi * std::min (hz, 0.45 * rate) / rate;
        return { std::cos (w), std::sin (w) / (2.0 * q) };
    }

    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0;
        a1 = na1 / na0; a2 = na2 / na0;
    }

    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; // double, as low cutoffs at high rates need it
};

/** A gentle 6 dB per octave filter. */
class OnePole
{
public:
    void set (double hz, double rate) { a = static_cast<float> (1.0 - std::exp (-2.0 * pi * hz / rate)); }
    void reset()                      { z = 0.0f; }
    float lowPass (float x)           { return z += a * (x - z); }
    float highPass (float x)          { return x - lowPass (x); }

private:
    float a = 1.0f, z = 0.0f;
};

} // namespace house
