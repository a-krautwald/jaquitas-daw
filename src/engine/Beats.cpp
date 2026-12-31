#include "Beats.h"

#include "Filters.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace house
{
namespace
{
constexpr std::size_t numBands = 8;
constexpr double framesPerSecond = 100.0;
using Bands = std::array<float, numBands>;

float monoAt (const Sample& s, std::size_t i) { return s.right.empty() ? s.left[i] : 0.5f * (s.left[i] + s.right[i]); }

/** A plain Fourier transform for one size. */
class Fourier
{
public:
    explicit Fourier (std::size_t n) : turns (n / 2), order (n)
    {
        for (std::size_t i = 0; i < turns.size(); ++i)
            turns[i] = std::polar (1.0f, static_cast<float> (-2.0 * pi * static_cast<double> (i) / static_cast<double> (n)));
        for (std::size_t i = 1, j = 0; i < n; ++i)
        {
            auto bit = n / 2;
            for (; (j & bit) != 0; bit /= 2)
                j ^= bit;
            j ^= bit;
            order[i] = j;
        }
    }

    void run (std::vector<std::complex<float>>& x) const
    {
        const auto n = order.size();
        for (std::size_t i = 0; i < n; ++i)
            if (i < order[i])
                std::swap (x[i], x[order[i]]);
        for (std::size_t half = 1; half < n; half *= 2)
            for (std::size_t start = 0; start < n; start += 2 * half)
                for (std::size_t i = 0; i < half; ++i)
                {
                    const auto a = x[start + i], c = x[start + i + half], t = turns[i * (n / 2 / half)];
                    const std::complex<float> b { c.real() * t.real() - c.imag() * t.imag(), c.real() * t.imag() + c.imag() * t.real() };
                    x[start + i] = a + b;
                    x[start + i + half] = a - b;
                }
    }

private:
    std::vector<std::complex<float>> turns;
    std::vector<std::size_t> order;
};

/** How loud each band is, in a hundred frames a second. Logarithmic, as we hear it. */
std::vector<Bands> listen (const Sample& s, const Working& working)
{
    const auto size = static_cast<std::size_t> (s.rate > 60000.0 ? 2048 : s.rate > 30000.0 ? 1024 : 512);
    const auto hop = s.rate / framesPerSecond;
    const auto length = s.left.size();
    std::vector<Bands> frames (static_cast<std::size_t> (static_cast<double> (length) / hop) + 1);
    std::vector<float> window (size);
    for (std::size_t i = 0; i < size; ++i)
        window[i] = static_cast<float> ((0.5 - 0.5 * std::cos (2.0 * pi * static_cast<double> (i) / static_cast<double> (size))) * 4.0 / static_cast<double> (size));
    std::array<std::size_t, numBands + 1> edges {};
    constexpr std::array<double, numBands + 1> hz { 30.0, 120.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };
    for (std::size_t b = 0; b < edges.size(); ++b)
        edges[b] = std::clamp<std::size_t> (static_cast<std::size_t> (std::lround (hz[b] / s.rate * static_cast<double> (size))), b + 1, size / 2);

    const Fourier fourier (size);
    std::vector<std::complex<float>> x (size);
    for (std::size_t n = 0; n < frames.size(); n += 2)
    {
        if (n % 512 == 0 && working && ! working (static_cast<float> (n) / static_cast<float> (frames.size())))
            return {};
        // Two frames in one go: one as the real part, and one as the imaginary.
        const auto start = [&] (std::size_t frame) { return static_cast<std::ptrdiff_t> (static_cast<double> (frame) * hop) - static_cast<std::ptrdiff_t> (size / 2); };
        const auto at = [&] (std::ptrdiff_t i) { return i >= 0 && i < static_cast<std::ptrdiff_t> (length) ? monoAt (s, static_cast<std::size_t> (i)) : 0.0f; };
        for (std::size_t i = 0; i < size; ++i)
            x[i] = { window[i] * at (start (n) + static_cast<std::ptrdiff_t> (i)), window[i] * at (start (n + 1) + static_cast<std::ptrdiff_t> (i)) };
        fourier.run (x);
        for (std::size_t b = 0; b < numBands; ++b)
        {
            auto first = 0.0f, second = 0.0f;
            for (auto k = edges[b]; k < std::max (edges[b] + 1, edges[b + 1]) && k < size / 2; ++k)
            {
                const auto p = x[k], q = std::conj (x[size - k]);
                first += 0.25f * std::norm (p + q);
                second += 0.25f * std::norm (p - q);
            }
            frames[n][b] = std::log (1.0e-6f + first);
            if (n + 1 < frames.size())
                frames[n + 1][b] = std::log (1.0e-6f + second);
        }
    }
    return frames;
}

/** How much starts in every frame, without the slow ups and downs of the song. */
std::vector<float> startsIn (const std::vector<Bands>& frames)
{
    std::vector<float> starts (frames.size(), 0.0f);
    for (std::size_t n = 2; n < frames.size(); ++n)
        for (std::size_t b = 0; b < numBands; ++b)
            starts[n] += (b == 0 ? 3.0f : 1.0f) * std::max (0.0f, frames[n][b] - frames[n - 2][b]); // the kick counts most

    constexpr std::size_t around = 50;
    std::vector<double> sum (starts.size() + 1, 0.0);
    for (std::size_t n = 0; n < starts.size(); ++n)
        sum[n + 1] = sum[n] + static_cast<double> (starts[n]);
    auto total = 0.0;
    for (std::size_t n = 0; n < starts.size(); ++n)
    {
        const auto from = n > around ? n - around : 0, to = std::min (starts.size(), n + around + 1);
        starts[n] = std::max (0.0f, starts[n] - static_cast<float> ((sum[to] - sum[from]) / static_cast<double> (to - from)));
        total += static_cast<double> (starts[n] * starts[n]);
    }
    if (const auto scale = static_cast<float> (std::sqrt (total / static_cast<double> (std::max<std::size_t> (1, starts.size())))); scale > 1.0e-6f)
        for (auto& x : starts)
            x /= scale;
    return starts;
}

double between (const std::vector<float>& x, double at)
{
    if (at < 0.0 || at >= static_cast<double> (x.size()) - 1.0)
        return 0.0;
    const auto i = static_cast<std::size_t> (at);
    const auto t = at - static_cast<double> (i);
    return (1.0 - t) * static_cast<double> (x[i]) + t * static_cast<double> (x[i + 1]);
}

/** How many frames there are to a beat, roughly. */
double roughPeriod (const std::vector<float>& starts)
{
    constexpr std::size_t longest = 420;
    std::vector<float> alike (longest + 2, 0.0f);
    for (std::size_t lag = 20; lag < alike.size() && lag < starts.size(); ++lag)
    {
        auto sum = 0.0f;
        for (std::size_t n = lag; n < starts.size(); ++n)
            sum += starts[n] * starts[n - lag];
        alike[lag] = sum / static_cast<float> (starts.size() - lag);
    }
    auto best = 0.0, period = 50.0;
    for (auto bpm = 65.0; bpm <= 190.0; bpm *= 1.002)
    {
        const auto p = 60.0 * framesPerSecond / bpm;
        const auto octaves = std::log2 (bpm / 122.0) / 0.7; // most of what a house DJ plays is near this
        const auto score = (between (alike, p) + between (alike, 2.0 * p) + 0.5 * between (alike, 3.0 * p) + between (alike, 4.0 * p)) * std::exp (-0.5 * octaves * octaves);
        if (score > best)
        {
            best = score;
            period = p;
        }
    }
    return period;
}

/** The one tempo that fits the whole song best. The longer the song, the closer it gets. */
double finePeriod (const std::vector<float>& starts, double rough)
{
    const auto strength = [&starts] (double period)
    {
        auto total = 0.0;
        // Whole beats hardly count: where the offbeats take over from the kick, half a beat too many would look right.
        for (const auto& [harmonic, weight] : { std::pair { 1.0, 0.2 }, std::pair { 2.0, 1.0 }, std::pair { 4.0, 1.0 } })
        {
            // A turning arrow, instead of a sine for every frame
            const auto turn = std::polar (1.0, 2.0 * pi * harmonic / period);
            std::complex<double> arrow { 1.0, 0.0 }, sum;
            for (const auto x : starts)
            {
                sum += static_cast<double> (x) * arrow;
                arrow *= turn;
            }
            total += weight * std::norm (sum);
        }
        return total;
    };
    auto best = 0.0, period = rough;
    const auto search = [&] (double centre, double reach, double step)
    {
        best = 0.0;
        for (auto x = -reach; x <= reach; x += step)
            if (const auto s = strength (centre * (1.0 + x)); s > best)
            {
                best = s;
                period = centre * (1.0 + x);
            }
    };
    // Each step moves the last beat by a twentieth of a beat, so that none of the narrow peaks is missed.
    const auto beats = static_cast<double> (starts.size()) / rough;
    const auto step = std::min (0.002, 0.05 / beats);
    search (rough, 0.025, step);
    search (period, step, step / 12.0);
    return period;
}

/** The frame of the first beat, for beats that are equally far apart. */
double phaseOf (const std::vector<float>& starts, double period)
{
    auto best = -1.0, phase = 0.0;
    for (auto p = 0.0; p < period; p += 0.5)
    {
        auto sum = 0.0;
        for (auto at = p; at < static_cast<double> (starts.size()); at += period)
            sum += between (starts, at);
        if (sum > best)
        {
            best = sum;
            phase = p;
        }
    }
    return phase;
}

/** How much it sounds like there's a kick on these beats, and not the bass or the hats that often fall between them. */
double kickAt (const std::vector<Bands>& frames, double phase, double period)
{
    auto sum = 0.0;
    auto count = 0;
    for (auto at = phase; at + 4.0 < static_cast<double> (frames.size()); at += period)
        if (at >= 2.0)
        {
            const auto n = static_cast<std::size_t> (at);
            const auto rise = [&frames, n] (std::size_t b) { return static_cast<double> (std::max (0.0f, std::max (frames[n + 1][b], frames[n + 2][b]) - frames[n - 2][b])); };
            sum += rise (0) + 0.5 * rise (1) + static_cast<double> (frames[n + 3][0]);
            ++count;
        }
    return sum / std::max (1, count);
}

/** Goes from beat to beat, for songs where people played the drums. This is the method of Dan Ellis, "Beat Tracking by Dynamic Programming". */
std::vector<double> follow (const std::vector<float>& starts, double period)
{
    std::vector<float> score (starts);
    std::vector<int> before (starts.size(), -1);
    const auto nearest = static_cast<std::size_t> (period / 2.0), farthest = static_cast<std::size_t> (2.0 * period);
    std::vector<float> cost (farthest + 1, 0.0f);
    for (auto d = nearest; d <= farthest; ++d)
    {
        const auto off = std::log (static_cast<double> (d) / period);
        cost[d] = static_cast<float> (120.0 * off * off);
    }
    for (std::size_t n = nearest; n < starts.size(); ++n)
    {
        auto best = 0.0f;
        for (auto d = nearest; d <= std::min (farthest, n); ++d)
            if (const auto s = score[n - d] - cost[d]; s > best)
            {
                best = s;
                before[n] = static_cast<int> (n - d);
            }
        score[n] += best;
    }
    const auto lastBeat = starts.size() - std::min (starts.size(), static_cast<std::size_t> (period));
    auto n = static_cast<int> (std::max_element (score.begin() + static_cast<std::ptrdiff_t> (lastBeat), score.end()) - score.begin());
    std::vector<double> beats;
    for (; n >= 0; n = before[static_cast<std::size_t> (n)])
        beats.push_back (n);
    std::reverse (beats.begin(), beats.end());

    // People don't jump back and forth by a hundredth of a second, so each beat goes on the line through its neighbours.
    auto smooth = beats;
    constexpr std::ptrdiff_t reach = 4;
    const auto count = static_cast<std::ptrdiff_t> (beats.size());
    for (std::ptrdiff_t i = 0; i < count; ++i)
    {
        const auto from = std::max<std::ptrdiff_t> (0, i - reach), to = std::min (count - 1, i + reach);
        double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, m = 0.0;
        for (auto j = from; j <= to; ++j)
        {
            const auto x = static_cast<double> (j - i), y = beats[static_cast<std::size_t> (j)];
            sx += x; sy += y; sxx += x * x; sxy += x * y; m += 1.0;
        }
        if (const auto d = m * sxx - sx * sx; d > 0.0)
            smooth[static_cast<std::size_t> (i)] = (sy * sxx - sx * sxy) / d;
    }
    return smooth;
}

/** How far from the beats the sounds on them really begin, in samples. It lays all the beats on top of each other to find out. */
double offsetOf (const Sample& s, const std::vector<double>& beats)
{
    const auto unit = s.rate / 1000.0;
    constexpr int reach = 45;
    std::vector<double> loud (2 * reach + 1, 0.0);
    for (const auto beat : beats)
    {
        // Both the loudness and the edges, since a kick may have little of one, and a hat of the other
        std::array<double, 2 * reach + 1> level {}, edges {};
        auto loudest = 0.0, sharpest = 0.0;
        for (int m = -reach; m <= reach; ++m)
        {
            const auto from = beat + m * unit;
            if (from < 1.0 || from + unit >= static_cast<double> (s.left.size()))
                continue;
            const auto at = static_cast<std::size_t> (m + reach);
            for (auto i = static_cast<std::size_t> (from); i < static_cast<std::size_t> (from + unit); ++i)
            {
                level[at] += std::abs (static_cast<double> (monoAt (s, i)));
                edges[at] += std::abs (static_cast<double> (monoAt (s, i) - monoAt (s, i - 1)));
            }
            loudest = std::max (loudest, level[at]);
            sharpest = std::max (sharpest, edges[at]);
        }
        if (loudest > 1.0e-3 * unit && sharpest > 0.0)
            for (std::size_t i = 0; i < loud.size(); ++i)
                loud[i] += level[i] / loudest + edges[i] / sharpest;
    }
    auto steepest = 0.0;
    std::size_t rise = reach;
    for (std::size_t i = 3; i + 3 < loud.size(); ++i)
        if (const auto r = (loud[i] + loud[i + 1] + loud[i + 2] - loud[i - 1] - loud[i - 2] - loud[i - 3]) * (1.0 - 0.01 * std::abs (static_cast<double> (i) - reach)); r > steepest)
        {
            steepest = r;
            rise = i;
        }
    if (steepest <= 0.0)
        return 0.0;
    // Back to where the rise begins
    const auto top = std::max ({ loud[rise], loud[rise + 1], loud[rise + 2] });
    const auto bottom = *std::min_element (loud.begin() + static_cast<std::ptrdiff_t> (rise > 8 ? rise - 8 : 0), loud.begin() + static_cast<std::ptrdiff_t> (rise) + 1);
    while (rise > 1 && loud[rise] > bottom + 0.15 * (top - bottom))
        --rise;
    return (static_cast<double> (rise) + 1.0 - reach) * unit;
}

/** A bar begins where the sound changes: a new chord, or a part that comes in or leaves. */
int firstOfBar (const std::vector<Bands>& frames, const std::vector<double>& beats)
{
    std::vector<Bands> each;
    for (std::size_t i = 0; i + 1 < beats.size(); ++i)
    {
        Bands sum {};
        const auto from = static_cast<std::size_t> (std::max (0.0, beats[i])), to = std::min (frames.size(), std::max (from + 1, static_cast<std::size_t> (std::max (0.0, beats[i + 1]))));
        for (auto n = from; n < to; ++n)
            for (std::size_t b = 0; b < numBands; ++b)
                sum[b] += frames[n][b] / static_cast<float> (to - from);
        each.push_back (sum);
    }
    std::array<double, 4> changes {};
    for (std::size_t i = 4; i + 4 <= each.size(); ++i)
    {
        auto change = 0.0;
        for (std::size_t b = 0; b < numBands; ++b)
        {
            auto step = 0.0f;
            for (std::size_t k = 0; k < 4; ++k)
                step += 0.25f * (each[i + k][b] - each[i - 1 - k][b]);
            change += static_cast<double> (step * step);
        }
        changes[i % 4] += change;
    }
    return static_cast<int> (std::max_element (changes.begin(), changes.end()) - changes.begin());
}

/** Where sounds begin in a loop, so that stretching leaves each of them whole and puts it at the right time. */
std::vector<double> onsetsOf (const Sample& s, double from, double to)
{
    const auto hop = s.rate / 500.0; // 2 ms
    const auto count = static_cast<std::size_t> (std::max (0.0, (to - from) / hop));
    std::vector<float> level (count, 0.0f);
    for (std::size_t n = 0; n < count; ++n)
    {
        const auto start = static_cast<std::size_t> (from + static_cast<double> (n) * hop), end = std::min (s.left.size(), static_cast<std::size_t> (from + static_cast<double> (n + 1) * hop));
        auto sum = 0.0f;
        for (auto i = std::max<std::size_t> (1, start); i < end; ++i)
        {
            // The difference brings out the sharp edges, over the bass that's there all the time.
            const auto x = monoAt (s, i), d = x - monoAt (s, i - 1);
            sum += 0.1f * x * x + 4.0f * d * d;
        }
        level[n] = std::log (1.0e-7f + sum / static_cast<float> (hop));
    }
    std::vector<double> found;
    constexpr std::size_t behind = 12, apart = 30; // 24 and 60 ms
    std::size_t last = 0;
    for (std::size_t n = 3; n < count; ++n)
    {
        auto quiet = 0.0f;
        const auto first = n > behind ? n - behind : 0;
        for (auto i = first; i < n; ++i)
            quiet += level[i] / static_cast<float> (n - first);
        if (level[n] > quiet + 1.4f && level[n] > -13.0f && (found.empty() ? n > 10 : n - last > apart))
        {
            // It began somewhere in this frame or the one before.
            const auto start = std::max<std::size_t> (1, static_cast<std::size_t> (from + static_cast<double> (n - 1) * hop)), end = std::min (s.left.size(), start + static_cast<std::size_t> (2.0 * hop));
            const auto edge = [&s] (std::size_t i) { return std::abs (monoAt (s, i) - monoAt (s, i - 1)); };
            auto sharpest = 0.0f;
            for (auto i = start; i < end; ++i)
                sharpest = std::max (sharpest, edge (i));
            auto at = start;
            while (at < end && edge (at) < 0.25f * sharpest)
                ++at;
            found.push_back (static_cast<double> (at) - 0.0003 * s.rate);
            last = n;
        }
    }
    return found;
}
} // namespace

//==============================================================================
double Beats::bpm (double rate, std::size_t from, std::size_t to) const
{
    return to > from && to < at.size() && at[to] > at[from] ? 60.0 * rate * static_cast<double> (to - from) / (at[to] - at[from]) : 0.0;
}

void Beats::halve (std::size_t keep)
{
    if (at.size() < 5)
        return;
    std::vector<double> fewer;
    for (auto i = keep % 2; i < at.size(); i += 2)
        fewer.push_back (at[i]);
    at = std::move (fewer);
    firstOfBar = static_cast<int> (keep / 2 % 4);
}

void Beats::divide()
{
    std::vector<double> more;
    for (std::size_t i = 0; i < at.size(); ++i)
    {
        more.push_back (at[i]);
        if (i + 1 < at.size())
            more.push_back (0.5 * (at[i] + at[i + 1]));
    }
    at = std::move (more);
    firstOfBar = 2 * firstOfBar % 4;
}

void Beats::move (double samples, double length)
{
    for (auto& b : at)
        b += samples;
    if (at.size() < 3)
        return;
    const auto first = at[1] - at[0], last = at[at.size() - 1] - at[at.size() - 2];
    if (at.front() < 0.0)
    {
        at.erase (at.begin());
        firstOfBar = (firstOfBar + 3) % 4;
    }
    else if (at.front() >= first)
    {
        at.insert (at.begin(), at.front() - first);
        firstOfBar = (firstOfBar + 1) % 4;
    }
    if (at.back() > length)
        at.pop_back();
    else if (at.back() + last <= length)
        at.push_back (at.back() + last);
}

Beats findBeats (const Sample& song, const Working& working)
{
    Beats result;
    const auto length = static_cast<double> (song.left.size());
    if (length < 1.0 * song.rate)
        return result;
    const auto frames = listen (song, [&working] (float p) { return ! working || working (0.9f * p); });
    if (frames.empty())
        return result;
    const auto starts = startsIn (frames);
    if (std::all_of (starts.begin(), starts.end(), [] (float x) { return x <= 0.0f; }))
        return result;
    const auto hop = song.rate / framesPerSecond;
    auto period = finePeriod (starts, roughPeriod (starts));
    auto phase = phaseOf (starts, period);
    if (const auto between = phase + (phase < period / 2.0 ? 0.5 : -0.5) * period; kickAt (frames, between, period) > kickAt (frames, phase, period) + 0.3)
        phase = between;
    if (working && ! working (0.95f))
        return result;

    // One tempo for the whole song, unless the beats that are followed one by one often fall somewhere else
    auto followed = follow (starts, period);
    auto near = 0.0, all = 0.0;
    for (const auto beat : followed)
    {
        const auto weight = std::min (3.0, std::max ({ between (starts, beat - 1.0), between (starts, beat), between (starts, beat + 1.0) }));
        const auto off = (beat - phase) / period;
        all += weight;
        near += std::abs (2.0 * off - std::round (2.0 * off)) * period < 7.0 ? weight : 0.0; // on the offbeat will do
    }
    result.isSteady = followed.size() < 12 || near > 0.6 * all;

    std::vector<double> beats;
    if (result.isSteady)
        for (auto at = phase; at * hop <= length; at += period)
            beats.push_back (at * hop);
    else
        for (const auto beat : followed)
            beats.push_back (beat * hop);
    const auto offset = offsetOf (song, beats);
    for (auto& b : beats)
        b += offset;

    // A file that is a loop already: a whole number of bars, from the first sample to the last
    if (length < 40.0 * song.rate)
        for (const auto count : { 4, 8, 16, 32, 64 })
        {
            // It should have something on its beats, though the offbeats may be louder.
            const auto each = length / count;
            auto here = 0.0, best = 0.0;
            for (int i = 1; i < count; ++i)
            {
                const auto beat = i * each / hop;
                here += std::max ({ between (starts, beat - 1.0), between (starts, beat), between (starts, beat + 1.0) });
                best += between (starts, phase + (i - 1) * period);
            }
            if (std::abs (each / (period * hop) - 1.0) < 0.012 && here > 0.4 * best)
            {
                beats.clear();
                for (int i = 0; i <= count; ++i)
                    beats.push_back (i * each);
                result.isSteady = true;
                result.at = beats;
                return result;
            }
        }

    // On to both ends of the song
    if (beats.size() < 2)
        return result;
    const auto first = beats[1] - beats[0], last = beats[beats.size() - 1] - beats[beats.size() - 2];
    while (! beats.empty() && beats.front() < 0.0)
        beats.erase (beats.begin());
    while (! beats.empty() && beats.back() > length)
        beats.pop_back();
    if (beats.empty())
        return result;
    std::vector<double> earlier;
    for (auto at = beats.front() - first; at >= 0.0; at -= first)
        earlier.push_back (at);
    beats.insert (beats.begin(), earlier.rbegin(), earlier.rend());
    while (beats.back() + last <= length)
        beats.push_back (beats.back() + last);

    auto inFrames = beats;
    for (auto& b : inFrames)
        b /= hop;
    result.firstOfBar = firstOfBar (frames, inFrames);
    result.at = std::move (beats);
    return result;
}

//==============================================================================
bool makeLoop (Sample& s, std::vector<double> beats)
{
    s.beats.clear();
    s.onsets.clear();
    if (beats.size() < 2 || beats.size() > 1 + 4 * maxClipBars || ! (beats.front() >= 0.0) || ! (beats.back() <= static_cast<double> (s.left.size())))
        return false;
    for (std::size_t i = 1; i < beats.size(); ++i)
        if (! (beats[i] - beats[i - 1] >= 0.1 * s.rate)) // which also refuses what isn't a number
            return false;
    s.beats = std::move (beats);

    // The loop's own start is always one of them.
    s.onsets.push_back ({ s.beats.front(), 0.0 });
    std::size_t beat = 0;
    for (const auto at : onsetsOf (s, s.beats.front(), s.beats.back()))
    {
        while (beat + 2 < s.beats.size() && at >= s.beats[beat + 1])
            ++beat;
        const auto when = static_cast<double> (beat) + (at - s.beats[beat]) / (s.beats[beat + 1] - s.beats[beat]);
        if (at > s.beats.front() + 0.03 * s.rate && at < s.beats.back() - 0.03 * s.rate)
            s.onsets.push_back ({ at, when });
    }
    return true;
}

namespace
{
std::shared_ptr<Sample> cut (const Sample& song, double from, double to)
{
    const auto size = static_cast<double> (song.left.size());
    const auto start = static_cast<std::ptrdiff_t> (std::clamp (from, 0.0, size)), end = static_cast<std::ptrdiff_t> (std::clamp (to, 0.0, size));
    auto piece = std::make_shared<Sample>();
    piece->name = song.name;
    piece->rate = song.rate;
    if (end > start)
    {
        piece->left.assign (song.left.begin() + start, song.left.begin() + end);
        if (! song.right.empty())
            piece->right.assign (song.right.begin() + start, song.right.begin() + end);
    }
    return piece;
}
} // namespace

SamplePtr cutLoop (const Sample& song, const std::vector<double>& beats, std::size_t from, std::size_t count)
{
    if (count == 0 || from + count >= beats.size())
        return nullptr;
    const auto around = 0.06 * song.rate;
    const auto start = std::floor (std::max (0.0, beats[from] - around));
    auto piece = cut (song, start, std::ceil (beats[from + count] + around));
    std::vector<double> own;
    for (auto i = from; i <= from + count; ++i)
        own.push_back (beats[i] - start);
    return makeLoop (*piece, std::move (own)) ? piece : nullptr;
}

SamplePtr cutSound (const Sample& song, double from, double to)
{
    auto piece = cut (song, from, to);
    if (piece->left.empty())
        return nullptr;
    // A cut in the middle of a sound would click.
    const auto fade = std::min (piece->left.size() / 2, static_cast<std::size_t> (0.003 * song.rate));
    for (auto* side : { &piece->left, &piece->right })
        for (std::size_t i = 0; i < fade && ! side->empty(); ++i)
        {
            const auto gain = static_cast<float> (i) / static_cast<float> (fade);
            if (from > 0.0)
                (*side)[i] *= std::min (1.0f, 3.0f * gain);
            if (to < static_cast<double> (song.left.size()))
                (*side)[side->size() - 1 - i] *= gain;
        }
    return piece;
}
} // namespace house
