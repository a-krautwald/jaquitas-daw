#include "Drums.h"

#include "Filters.h"

namespace house
{
namespace
{
constexpr double rate = 48000.0;

/** The same noise every time, so that a project sounds the same each time it's opened. */
class Noise
{
public:
    explicit Noise (std::uint32_t seed) : state (seed) {}
    float next()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float> (state) / 2147483648.0f - 1.0f;
    }

private:
    std::uint32_t state;
};

/** Calls generate (seconds, n) for each sample. */
template <typename Function>
std::vector<float> render (double seconds, Function&& generate)
{
    std::vector<float> out (static_cast<std::size_t> (seconds * rate));
    for (std::size_t n = 0; n < out.size(); ++n)
        out[n] = static_cast<float> (generate (static_cast<double> (n) / rate));
    return out;
}

double fall (double t, double seconds) { return t < 0.0 ? 0.0 : std::exp (-t / seconds); }

/** A tone whose pitch drops to its resting place, as the body of a drum does. */
class Drop
{
public:
    double next (double hz)
    {
        phase += hz / rate;
        phase -= std::floor (phase);
        return std::sin (2.0 * pi * phase);
    }

private:
    double phase = 0.0;
};

/** The six square waves behind the 808's metallic sounds, with rounded edges to avoid harsh digital tones. */
class Metal
{
public:
    explicit Metal (double pitch = 1.0) : tune (pitch) {}
    double next()
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < phases.size(); ++i)
            sum += square (phases[i], frequencies[i] * tune / rate);
        return sum / 6.0;
    }

    static double square (double& phase, double step)
    {
        phase += step;
        phase -= std::floor (phase);
        const auto edge = [step] (double p)
        {
            if (p < step)
                return -(1.0 - p / step) * (1.0 - p / step);
            if (p > 1.0 - step)
                return (1.0 - (1.0 - p) / step) * (1.0 - (1.0 - p) / step);
            return 0.0;
        };
        const auto half = phase < 0.5 ? phase + 0.5 : phase - 0.5;
        return (phase < 0.5 ? 1.0 : -1.0) + edge (phase) - edge (half);
    }

private:
    static constexpr std::array<double, 6> frequencies { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
    std::array<double, 6> phases { 0.0, 0.31, 0.62, 0.17, 0.48, 0.79 };
    double tune;
};

std::vector<float> makeKick (Kit kit)
{
    Noise noise (11);
    Biquad click;
    Drop body;
    if (kit == kit808)
    {
        click.lowPass (2200.0, rate);
        return render (1.6, [&] (double t)
        {
            const auto tone = body.next (48.5 + 55.0 * fall (t, 0.008) + 9.0 * fall (t, 0.06));
            const auto level = fall (t, 0.36) * (1.0 - fall (t, 0.0006));
            return std::tanh (1.15 * tone * level) + 0.35 * click.process (noise.next()) * fall (t, 0.0025);
        });
    }
    if (kit == kit909)
    {
        click.lowPass (5200.0, rate);
        return render (0.75, [&] (double t)
        {
            const auto tone = body.next (49.0 + 210.0 * fall (t, 0.009) + 55.0 * fall (t, 0.035));
            const auto level = (t < 0.045 ? 1.0 : fall (t - 0.045, 0.115)) * (1.0 - fall (t, 0.0003));
            return std::tanh (1.9 * tone * level) + 0.42 * click.process (noise.next()) * fall (t, 0.004);
        });
    }
    click.lowPass (3800.0, rate);
    return render (0.4, [&] (double t)
    {
        const auto tone = body.next (63.0 + 150.0 * fall (t, 0.011) + 30.0 * fall (t, 0.03));
        const auto level = (t < 0.02 ? 1.0 : fall (t - 0.02, 0.062)) * (1.0 - fall (t, 0.0003));
        return std::tanh (1.6 * tone * level) + 0.5 * click.process (noise.next()) * fall (t, 0.003);
    });
}

/** A few hands that aren't quite together, and then the room. */
std::vector<float> makeClap (Kit kit)
{
    Noise noise (23);
    Biquad band, low, high;
    const auto centre = kit == kit808 ? 1050.0 : kit == kit909 ? 1250.0 : 1500.0;
    const auto gap = kit == kit808 ? 0.0105 : kit == kit909 ? 0.0112 : 0.0095;
    const auto room = kit == kit808 ? 0.085 : kit == kit909 ? 0.07 : 0.05;
    band.peak (centre, rate, 1.6, 15.0);
    low.highPass (centre * 0.62, rate);
    high.lowPass (kit == kit808 ? 5200.0 : 7800.0, rate);
    return render (0.6, [&] (double t)
    {
        auto level = 0.0;
        for (int hand = 0; hand < 3; ++hand)
            if (const auto since = t - hand * gap; since >= 0.0 && since < gap)
                level = fall (since, 0.0035);
        if (t >= 3.0 * gap)
            level = fall (t - 3.0 * gap, 0.006) + 0.45 * fall (t - 3.0 * gap, room);
        return high.process (low.process (band.process (noise.next()))) * level;
    });
}

std::vector<float> makeSnare (Kit kit)
{
    Noise noise (37);
    Drop first, second;
    Biquad low, high;
    if (kit == kit808)
    {
        low.highPass (1800.0, rate);
        high.lowPass (9000.0, rate);
        return render (0.45, [&] (double t)
        {
            const auto tone = 0.75 * first.next (178.0 + 30.0 * fall (t, 0.004)) * fall (t, 0.055) + 0.4 * second.next (331.0) * fall (t, 0.032);
            return tone + 0.55 * high.process (low.process (noise.next())) * fall (t, 0.06);
        });
    }
    if (kit == kit909)
    {
        low.highPass (900.0, rate);
        high.lowPass (8800.0, rate);
        return render (0.5, [&] (double t)
        {
            const auto bend = 1.0 + 0.9 * fall (t, 0.008);
            const auto tone = 0.8 * first.next (186.0 * bend) * fall (t, 0.045) + 0.45 * second.next (284.0 * bend) * fall (t, 0.03);
            return std::tanh (1.4 * tone) + 0.62 * high.process (low.process (noise.next())) * (0.55 * fall (t, 0.022) + 0.6 * fall (t, 0.085));
        });
    }
    low.highPass (1500.0, rate);
    high.lowPass (9500.0, rate);
    return render (0.35, [&] (double t)
    {
        const auto tone = 0.9 * first.next (215.0 * (1.0 + 0.5 * fall (t, 0.006))) * fall (t, 0.035);
        return std::tanh (1.5 * tone) + 0.7 * high.process (low.process (noise.next())) * fall (t, 0.055);
    });
}

std::vector<float> makeHat (Kit kit, bool open)
{
    Noise noise (open ? 53u : 41u);
    // The 909 and 707 used recordings of real cymbals, which are denser and noisier than the 808's six tones.
    Metal metal (kit == kit808 ? 1.0 : kit == kit909 ? 1.83 : 2.35), shimmer (3.71);
    Biquad band, low, second;
    band.peak (kit == kit808 ? 7100.0 : kit == kit909 ? 9300.0 : 8000.0, rate, 0.9, 9.0);
    low.highPass (kit == kit808 ? 6800.0 : kit == kit909 ? 6200.0 : 5400.0, rate);
    second.highPass (kit == kit808 ? 6000.0 : kit == kit909 ? 5200.0 : 4200.0, rate);
    const auto grit = kit == kit808 ? 0.05 : kit == kit909 ? 0.5 : 0.35;
    const auto length = kit == kit808 ? (open ? 0.17 : 0.022) : kit == kit909 ? (open ? 0.15 : 0.028) : (open ? 0.12 : 0.02);
    return render (open ? 1.0 : 0.25, [&, length, grit] (double t)
    {
        const auto source = metal.next() + 0.6 * shimmer.next() * (kit == kit808 ? 0.0 : 1.0) + grit * noise.next();
        const auto level = (0.35 * fall (t, length * 0.2) + fall (t, length)) * (1.0 - fall (t, 0.0002));
        return second.process (low.process (band.process (static_cast<float> (source)))) * level;
    });
}

std::vector<float> makeCowbell()
{
    double a = 0.0, b = 0.4;
    Biquad band, low;
    band.peak (880.0, rate, 1.2, 9.0);
    low.highPass (480.0, rate);
    return render (0.7, [&] (double t)
    {
        const auto tone = Metal::square (a, 540.0 / rate) + Metal::square (b, 800.0 / rate);
        return low.process (band.process (static_cast<float> (0.4 * tone))) * (0.6 * fall (t, 0.012) + 0.5 * fall (t, 0.11));
    });
}

std::vector<float> makeRimshot()
{
    Drop a, b, c;
    Biquad low;
    low.highPass (260.0, rate);
    return render (0.2, [&] (double t)
    {
        const auto tone = 0.5 * a.next (223.0) + 0.7 * b.next (512.0) + 0.9 * c.next (1023.0);
        return low.process (static_cast<float> (std::tanh (3.2 * tone * fall (t, 0.0085)))) * (1.0 - fall (t, 0.0001));
    });
}

/** Small jingles that land just after each other. */
std::vector<float> makeTambourine()
{
    Noise noise (71);
    Metal metal (4.3);
    Biquad band, low;
    band.peak (9200.0, rate, 1.4, 10.0);
    low.highPass (6500.0, rate);
    return render (0.4, [&] (double t)
    {
        const auto level = 0.5 * fall (t, 0.006) + fall (t - 0.018, 0.035) + 0.5 * fall (t - 0.043, 0.04);
        return low.process (band.process (static_cast<float> (0.7 * metal.next() + 0.6 * noise.next()))) * level;
    });
}

/** The 707 played short recordings from small memory chips. Fewer levels and a lower rate give it its grain. */
void roughen (std::vector<float>& sound, int bits)
{
    Biquad before, after;
    before.lowPass (10500.0, rate);
    after.lowPass (11500.0, rate);
    const auto levels = static_cast<float> (1 << (bits - 1));
    float held = 0.0f;
    for (std::size_t n = 0; n < sound.size(); ++n)
    {
        const auto x = before.process (sound[n]);
        if (n % 2 == 0)
            held = std::round (x * levels) / levels;
        sound[n] = after.process (held);
    }
}

void scaleTo (std::vector<float>& sound, float peak)
{
    auto loudest = 0.0f;
    for (const auto x : sound)
        loudest = std::max (loudest, std::abs (x));
    for (auto& x : sound)
        x *= peak / loudest;
}
} // namespace

const char* nameOf (Kit kit, Drum drum)
{
    switch (drum)
    {
        case kick:       return "Kick";
        case clap:       return "Clap";
        case snare:      return "Snare";
        case closedHat:  return "Closed hat";
        case openHat:    return "Open hat";
        case percussion: return kit == kit707 ? "Tambourine" : kit == kit808 ? "Cowbell" : "Rimshot";
        case numDrums:   break;
    }
    return "";
}

SamplePtr makeDrum (Kit kit, Drum drum)
{
    auto sample = std::make_shared<Sample>();
    sample->rate = rate;
    sample->name = nameOf (kit, drum);
    auto& sound = sample->left;
    switch (drum)
    {
        case kick:       sound = makeKick (kit); break;
        case clap:       sound = makeClap (kit); break;
        case snare:      sound = makeSnare (kit); break;
        case closedHat:  sound = makeHat (kit, false); break;
        case openHat:    sound = makeHat (kit, true); break;
        case percussion: sound = kit == kit707 ? makeTambourine() : kit == kit808 ? makeCowbell() : makeRimshot(); break;
        case numDrums:   return sample;
    }
    scaleTo (sound, 0.95f);
    if (kit == kit707)
    {
        roughen (sound, drum == closedHat || drum == openHat || drum == percussion ? 6 : 8);
        scaleTo (sound, 0.95f);
    }

    // Ends in silence, whatever the envelope had left.
    const auto fade = std::min<std::size_t> (480, sound.size());
    for (std::size_t i = 0; i < fade; ++i)
        sound[sound.size() - 1 - i] *= static_cast<float> (i) / static_cast<float> (fade);
    return sample;
}

SamplePtr makeVoice()
{
    // A buzz with the overtones that a throat and mouth let through
    struct Formant
    {
        double hz, width, level;
    };
    constexpr std::array<Formant, 4> formants { { { 760.0, 110.0, 1.0 }, { 1180.0, 130.0, 0.65 }, { 2750.0, 200.0, 0.22 }, { 3600.0, 260.0, 0.12 } } };
    auto sample = std::make_shared<Sample>();
    sample->rate = rate;
    sample->name = "Voice";
    std::array<double, 2> phases { 0.0, 0.4 };
    const auto sing = [&] (std::size_t side)
    {
        Noise noise (91u + static_cast<std::uint32_t> (side));
        auto& phase = phases[side];
        return render (0.85, [&] (double t)
        {
            const auto hz = 220.0 * (1.0 - 0.06 * fall (t, 0.04)) * (1.0 + 0.009 * std::min (1.0, 4.0 * t) * std::sin (2.0 * pi * 5.4 * t + static_cast<double> (side))) * (side == 0 ? 0.999 : 1.001);
            phase += hz / rate;
            auto sum = 0.0;
            for (int h = 1; h <= 20; ++h)
            {
                auto level = 0.12 / h;
                for (const auto& f : formants)
                    level += f.level / (1.0 + std::pow ((hz * h - f.hz) / f.width, 2.0)) / std::sqrt (h);
                sum += level * std::sin (2.0 * pi * std::fmod (phase * h, 1.0));
            }
            const auto breath = 0.05 * static_cast<double> (noise.next());
            return (sum + breath) * std::min (1.0, t / 0.018) * (0.35 + 0.65 * fall (t, 0.28)) * std::min (1.0, (0.85 - t) / 0.25);
        });
    };
    sample->left = sing (0);
    sample->right = sing (1);
    scaleTo (sample->left, 0.8f);
    scaleTo (sample->right, 0.8f);
    return sample;
}
} // namespace house
