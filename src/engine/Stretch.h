#pragma once

#include "Voices.h"

namespace house
{
/** How to play a loop. Places are in beats from its start. */
struct LoopPlayback
{
    float velocity = 1.0f, semitones = 0.0f, length = 1.0f;
    double from = 0.0, to = 0.0;
    bool repeats = true; // goes round until it's released, instead of stopping at the end
};

/** Plays a loop at any tempo without changing its pitch, and at any pitch without changing its tempo.

    The sound itself is always read at its own speed. Where that would get too far from where the beat is, it jumps to a place nearby
    that looks the same and fades across. Every drum hit in it starts exactly on time and is never played twice, because the jumps keep clear of them.
    At the loop's own tempo there's nothing to jump for, so it comes out as it was. */
class LoopVoice
{
public:
    void start (SamplePtr sound, const LoopPlayback& p, double outputRate)
    {
        sample = std::move (sound);
        active = sample != nullptr && sample->isLoop();
        if (! active)
            return;
        rate = outputRate;
        repeats = p.repeats;
        beat = std::clamp (p.from, 0.0, numBeats() - 0.01);
        end = p.repeats ? 1.0e18 : p.to;
        level = 0.0f;
        fade = 1.0f;
        fadeStep = 0.0f;
        tapFade = 1.0f;
        nextEvent = 0;
        while (eventBeat (nextEvent) <= beat + 1.0e-6)
            ++nextEvent;
        position = placeOf (beat);
        untilCheck = checkEvery();
        carryOn (p, beat);
    }

    /** The same loop goes on, at another loudness or pitch. Puts it right if it was off by a hair. */
    void carryOn (const LoopPlayback& p, double at)
    {
        gain = p.velocity;
        envelope = 1.0f;
        decay = p.length >= 0.995f ? 1.0f : static_cast<float> (std::exp (-1.0 / ((0.015 + 1.2 * static_cast<double> (p.length * p.length)) * rate)));
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.0007 * rate)));
        step = std::exp2 (static_cast<double> (p.semitones) / 12.0) * sample->rate / rate;
        beat += apart (at);
    }

    /** Whether it's this loop, and about there. */
    bool isAt (const SamplePtr& sound, double at) const { return active && repeats && fadeStep <= 0.0f && sample == sound && std::abs (apart (at)) < 0.03; }
    bool isRepeating() const { return active && repeats && fadeStep <= 0.0f; }

    /** In beats from the start of the loop. */
    double place() const { return beat - numBeats() * std::floor (beat / numBeats()); }

    void release()
    {
        if (fadeStep <= 0.0f)
            fadeStep = static_cast<float> (1.0 / (0.004 * rate));
    }
    void stop() { active = false; }

    Stereo next (double beatsPerSample)
    {
        if (! active)
            return {};
        if (fade <= 0.0f || (envelope < 1.0e-5f && ! repeats))
        {
            active = false;
            return {};
        }

        const auto left = (eventBeat (nextEvent) - beat) / beatsPerSample; // samples until the next hit
        if (left <= hitFade * rate)
            startHit();
        else if (--untilCheck <= 0)
            keepUp (left - hitFade * rate);
        if (beat >= end - 0.004 * rate * beatsPerSample)
            release();

        auto out = read (position);
        if (tapFade < 1.0f)
        {
            const auto old = read (oldPosition);
            out = { old.left + tapFade * (out.left - old.left), old.right + tapFade * (out.right - old.right) };
            tapFade += tapFadeStep;
            oldPosition += step;
        }
        position += step;
        beat += beatsPerSample;
        level += smoothing * (gain * envelope - level);
        envelope *= decay;
        const auto volume = level * fade;
        fade -= fadeStep;
        return { volume * out.left, volume * out.right };
    }

private:
    static constexpr double hitFade = 0.003, jumpFade = 0.010, reach = 0.012; // seconds

    double numBeats() const { return static_cast<double> (sample->beats.size() - 1); }
    int checkEvery() const  { return static_cast<int> (0.015 * rate); }

    /** From here to there, whichever way round is shorter. */
    double apart (double at) const
    {
        const auto n = numBeats(), d = at - beat;
        return repeats ? d - n * std::round (d / n) : d;
    }

    /** Hits are counted on from one round to the next. */
    double eventBeat (std::size_t event) const
    {
        const auto n = sample->onsets.size();
        return numBeats() * static_cast<double> (event / n) + sample->onsets[event % n].beat;
    }

    /** Where a beat is in the sound. */
    double placeOf (double b) const
    {
        const auto n = numBeats();
        b -= n * std::floor (b / n);
        const auto i = std::min (static_cast<std::size_t> (b), sample->beats.size() - 2);
        return sample->beats[i] + (b - static_cast<double> (i)) * (sample->beats[i + 1] - sample->beats[i]);
    }

    Stereo read (double at) const
    {
        const auto index = static_cast<std::size_t> (std::max (0.0, at));
        const auto t = static_cast<float> (std::max (0.0, at) - static_cast<double> (index));
        const auto l = readBetween (sample->left, index, t);
        return { l, sample->right.empty() ? l : readBetween (sample->right, index, t) };
    }

    void jump (double to, double seconds)
    {
        oldPosition = position;
        position = std::max (0.0, to);
        tapFade = 0.0f;
        tapFadeStep = static_cast<float> (1.0 / std::max (1.0, seconds * rate));
        untilCheck = checkEvery();
    }

    void startHit()
    {
        const auto isStart = nextEvent % sample->onsets.size() == 0;
        const auto to = sample->onsets[nextEvent % sample->onsets.size()].at - hitFade * rate * step;
        if (isStart || std::abs (to - position) > 0.0005 * sample->rate)
            jump (to, hitFade);
        untilCheck = checkEvery();
        ++nextEvent;
    }

    void keepUp (double samplesLeft)
    {
        untilCheck = checkEvery();
        const auto fadeTime = std::min (jumpFade * rate, samplesLeft);
        if (fadeTime < 0.002 * rate)
            return;
        const auto event = nextEvent % sample->onsets.size();
        const auto nextHit = event == 0 ? sample->beats.back() : sample->onsets[event].at;
        const auto ideal = placeOf (beat);
        // Mustn't get to the next hit before its time
        const auto ahead = step * std::min (samplesLeft + hitFade * rate, checkEvery() + fadeTime);
        const auto range = reach * sample->rate;
        const auto highest = std::min (ideal + range, nextHit - ahead);
        const auto lowest = std::max (0.0, std::min (ideal, highest) - range);
        if ((position >= lowest && position <= highest + 0.0003 * sample->rate) || highest <= 0.0)
            return;
        jump (mostAlike (lowest, highest), fadeTime / rate);
    }

    float mono (std::ptrdiff_t i) const
    {
        if (i < 0 || i >= static_cast<std::ptrdiff_t> (sample->left.size()))
            return 0.0f;
        const auto x = static_cast<std::size_t> (i);
        return sample->right.empty() ? sample->left[x] : sample->left[x] + sample->right[x];
    }

    /** The place whose sound is most like what would have come next. First roughly, then to the sample. */
    double mostAlike (double lowest, double highest) const
    {
        const auto here = static_cast<std::ptrdiff_t> (position);
        const auto low = static_cast<std::ptrdiff_t> (std::ceil (lowest)), high = std::max (low, static_cast<std::ptrdiff_t> (highest));
        const auto length = static_cast<std::ptrdiff_t> (jumpFade * sample->rate);
        const auto alike = [&] (std::ptrdiff_t at, std::ptrdiff_t stride)
        {
            auto product = 0.0f, energy = 1.0e-9f;
            for (std::ptrdiff_t i = 0; i < length; i += stride)
            {
                const auto a = mono (here + i), b = mono (at + i);
                product += a * b;
                energy += b * b;
            }
            return product / std::sqrt (energy);
        };
        const auto search = [&] (std::ptrdiff_t from, std::ptrdiff_t to, std::ptrdiff_t stride)
        {
            auto best = from;
            auto most = -1.0e9f;
            for (auto at = from; at <= to; at += stride)
                if (const auto x = alike (at, stride); x > most)
                {
                    most = x;
                    best = at;
                }
            return best;
        };
        constexpr std::ptrdiff_t coarse = 6;
        const auto rough = search (low, high, coarse);
        const auto best = search (std::max (low, rough - coarse), std::min (high, rough + coarse), 1);
        return static_cast<double> (best) + position - static_cast<double> (here);
    }

    SamplePtr sample; // the engine keeps another reference, so letting go of this one never frees memory
    double rate = 48000.0, beat = 0.0, end = 0.0, step = 1.0, position = 0.0, oldPosition = 0.0;
    std::size_t nextEvent = 0;
    int untilCheck = 0;
    float gain = 0.0f, level = 0.0f, envelope = 1.0f, decay = 1.0f, smoothing = 1.0f, fade = 0.0f, fadeStep = 0.0f, tapFade = 1.0f, tapFadeStep = 0.0f;
    bool active = false, repeats = true;
};

/** Two voices, so that the last loop can fade out while the next has started. */
class LoopVoices
{
public:
    void play (const SamplePtr& sound, const LoopPlayback& p, double rate)
    {
        if (p.repeats && voices[latest].isAt (sound, p.from))
            return voices[latest].carryOn (p, p.from);
        release();
        latest = 1 - latest;
        voices[latest].start (sound, p, rate);
    }

    bool isRepeating() const { return voices[latest].isRepeating(); }
    /** Or -1 when there's nothing playing. */
    double place() const { return isRepeating() ? voices[latest].place() : -1.0; }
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
    Stereo next (double beatsPerSample)
    {
        const auto a = voices[0].next (beatsPerSample), b = voices[1].next (beatsPerSample);
        return { a.left + b.left, a.right + b.right };
    }

private:
    std::array<LoopVoice, 2> voices;
    std::size_t latest = 0;
};
} // namespace house
