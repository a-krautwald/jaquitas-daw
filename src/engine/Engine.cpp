#include "Engine.h"

#include "Drums.h"

#include <type_traits>

namespace house
{
static_assert (std::is_trivially_copyable_v<Settings>); // or copying it on the audio thread could allocate

namespace
{
/** Knobs feel even when the sound follows the square of their position. */
float loudness (float knob) { return 1.25f * knob * knob; }
} // namespace

Engine::Engine()
{
    for (std::size_t kit = 0; kit < kits.size(); ++kit)
        for (std::size_t drum = 0; drum < numDrums; ++drum)
            kits[kit][drum] = makeDrum (static_cast<Kit> (kit), static_cast<Drum> (drum));
    voice = makeVoice();
    show (0, loops);
    set ({});
    prepare (rate);
}

void Engine::prepare (double sampleRate)
{
    rate = sampleRate;
    smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.01 * rate)));
    takeChanges();
    bass.prepare (rate);
    bass.set (settings.bass);
    bassStages.prepare (rate, 0.35);
    lead.prepare (rate);
    lead.set (settings.lead);
    leadStages.prepare (rate, 0.14);
    echo.prepare (rate);
    room.prepare (rate);
    updateEffects();
    echo.reset();
    limiter.prepare (rate);
    for (auto& tone : tones)
        tone.prepare (rate);
    for (auto& voices : drumVoices)
        voices.stop();
    sampler.stop();
    playing = false;
    sinceKick = 1.0e9;
    for (std::size_t i = 0; i < drumLevels.size(); ++i)
        drumLevels[i] = loudness (settings.drums[i].level);
    for (std::size_t i = 0; i < faders.size(); ++i)
    {
        faders[i] = loudness (settings.channels[i].level);
        echoSends[i] = loudness (settings.channels[i].echo);
        roomSends[i] = loudness (settings.channels[i].room);
    }
    volume = loudness (settings.volume);
    pump = settings.pump;
}

//==============================================================================
void Engine::set (const Project& project)
{
    Sounds wanted;
    const auto& kit = kits[static_cast<std::size_t> (std::clamp (project.settings.kit, 0, numKits - 1))];
    const auto keep = [this] (SamplePtr& target, const SamplePtr& own, const SamplePtr& builtIn)
    {
        target = own != nullptr ? own : builtIn;
        if (std::find (kept.begin(), kept.end(), target) == kept.end())
            kept.push_back (target);
    };
    for (std::size_t i = 0; i < wanted.drums.size(); ++i)
        keep (wanted.drums[i], project.samples[i], kit[i]);
    keep (wanted.sampler, project.samplerSound, voice);

    lock.enter();
    newSettings = project.settings;
    std::swap (newSounds, wanted);
    changed = true;
    lock.exit();
    wanted = {};

    // Samples that nothing else refers to any more are freed here, so that the audio thread never has to.
    std::erase_if (kept, [] (const SamplePtr& s) { return s.use_count() == 1; });
}

void Engine::play() { shouldPlay = true; }
void Engine::stop() { shouldPlay = false; }

void Engine::finish()
{
    ringsOut = true;
    shouldPlay = false;
}

void Engine::seek (int to) { wantedBar = std::clamp (to, 0, numBars - 1); }

Engine::Bar Engine::currentBar() const
{
    const auto packed = shownBar.load (std::memory_order_relaxed);
    Bar b;
    b.number = static_cast<int> (packed >> 32);
    for (std::size_t i = 0; i < b.loops.size(); ++i)
        b.loops[i] = static_cast<std::int8_t> (static_cast<int> ((packed >> (8 * i)) & 0xff) - 1);
    return b;
}

void Engine::show (int number, const Loops& playingLoops)
{
    auto packed = static_cast<std::uint64_t> (number) << 32;
    for (std::size_t i = 0; i < playingLoops.size(); ++i)
        packed |= static_cast<std::uint64_t> (playingLoops[i] + 1) << (8 * i);
    shownBar.store (packed, std::memory_order_relaxed);
}

//==============================================================================
void Engine::takeChanges()
{
    if (! lock.tryEnter())
        return; // the next block will do
    const auto isNew = changed;
    if (changed)
    {
        settings = newSettings;
        sounds = newSounds;
        changed = false;
    }
    lock.exit();
    if (isNew)
    {
        bass.set (settings.bass);
        lead.set (settings.lead);
        updateEffects();
    }
}

void Engine::updateEffects()
{
    echo.set (45000.0f / settings.bpm, 4.2f, 5.5f); // three steps, which falls between the beats
    room.set (2.1f, 6.5f);
}

void Engine::hit (Drum drum, float velocity)
{
    const auto index = static_cast<std::size_t> (drum);
    const auto& sound = settings.drums[index];
    drumVoices[index].play (sounds.drums[index], { velocity, semitonesOf (sound.tune) + semitonesOf (settings.drumPitch), sound.length }, rate);

    // It's the same pair of cymbals, so closing them ends the open sound.
    if (drum == closedHat)
        drumVoices[openHat].release();
    if (drum == openHat)
        drumVoices[closedHat].release();
    if (drum == kick)
    {
        sinceKick = 0.0;
        pumpLength = 0.7 * 60.0 / static_cast<double> (settings.bpm) * rate;
    }
}

void Engine::playNote (Part part, const NoteStep& note)
{
    if (note.note < 0 || note.note >= numNotes)
        return;
    const auto held = static_cast<int> (15.0 / static_cast<double> (settings.bpm) * rate); // a step
    if (part == bassPart)
        bass.play (note, held);
    else if (part == leadPart)
        lead.play (note, held);
    else if (part == samplerPart)
    {
        const auto& s = settings.sampler;
        Playback p;
        p.velocity = note.accent ? 1.0f : 0.8f;
        p.semitones = std::round (semitonesOf (s.pitch));
        p.length = s.length;
        p.from = 0.95f * s.start;
        if (s.chops)
        {
            const auto size = (1.0f - p.from) / static_cast<float> (numNotes);
            p.from += size * static_cast<float> (note.note);
            p.to = note.note == numNotes - 1 ? 1.0f : p.from + size;
        }
        else
            p.semitones += static_cast<float> (scale[static_cast<std::size_t> (note.note)]);
        sampler.play (sounds.sampler, p, rate);
    }
}

void Engine::silence()
{
    for (auto& voices : drumVoices)
        voices.release();
    bass.release();
    lead.release();
    sampler.release();
}

bool Engine::startBar()
{
    const auto now = wantedMode.load();
    if (const auto to = wantedBar.exchange (-1); to >= 0)
        bar = to;
    if (now != Mode::loop && bar >= (now == Mode::song ? lengthOf (settings.song) : numBars))
        return false;
    for (std::size_t i = 0; i < loops.size(); ++i)
        loops[i] = now == Mode::song   ? std::min (settings.song[i][static_cast<std::size_t> (bar)], static_cast<std::int8_t> (numLoops - 1))
                   : settings.on[i] ? static_cast<std::int8_t> (std::clamp (settings.loop[i], 0, numLoops - 1))
                                    : static_cast<std::int8_t> (-1);
    show (bar, loops);
    if (now != Mode::loop)
        ++bar;
    return true;
}

void Engine::startStep()
{
    shownStep.store (step, std::memory_order_relaxed);
    const auto now = static_cast<std::size_t> (step);
    if (loops[drumPart] >= 0)
    {
        const auto& hits = settings.drumLoops[static_cast<std::size_t> (loops[drumPart])].hits;
        // Closed before open, so that the open hat is the one that rings when both are on.
        for (const auto drum : { kick, clap, snare, closedHat, openHat, percussion })
            if (const auto h = hits[static_cast<std::size_t> (drum)][now]; h != Hit::off)
                hit (drum, h == Hit::accent ? 1.0f : 0.72f);
    }
    for (const auto part : { bassPart, leadPart, samplerPart })
        if (loops[part] >= 0)
            playNote (part, settings.noteLoops[part][static_cast<std::size_t> (loops[part])][now]);

    // Swing makes every other step late, and by up to a third of a step.
    const auto length = 15.0 / static_cast<double> (settings.bpm) * rate;
    const auto late = length * static_cast<double> (settings.swing) / 3.0;
    untilNextStep += step % 2 == 0 ? length + late : length - late;
    step = (step + 1) % numSteps;
}

/** Turns everything but the drums down for a moment at every kick, which gives the kick room and makes the track breathe. */
float Engine::pumpGain()
{
    const auto drop = 0.006 * rate;
    if (sinceKick > pumpLength)
        return 1.0f;
    const auto x = sinceKick < drop ? 1.0 - sinceKick / drop : (sinceKick - drop) / (pumpLength - drop);
    sinceKick += 1.0;
    return 1.0f - 0.9f * pump * static_cast<float> (1.0 - x * x * (3.0 - 2.0 * x));
}

void Engine::process (float* left, float* right, int numSamples)
{
    takeChanges();

    if (const auto wanted = shouldPlay.load(); wanted != playing)
    {
        playing = wanted;
        if (playing)
        {
            step = 0;
            untilNextStep = 0.0;
        }
        else
        {
            if (! ringsOut.exchange (false))
                silence();
            shownStep.store (-1, std::memory_order_relaxed);
            bar = currentBar().number; // carries on from the start of the bar it was in
            show (bar, { -1, -1, -1, -1 });
        }
    }
    if (! playing)
        if (const auto to = wantedBar.exchange (-1); to >= 0)
        {
            bar = to;
            show (bar, { -1, -1, -1, -1 });
        }
    if (const auto drum = triedDrum.exchange (-1); drum >= 0 && drum < numDrums)
        hit (static_cast<Drum> (drum), 0.85f);
    for (const auto part : { bassPart, leadPart, samplerPart })
        if (const auto note = triedNotes[part].exchange (-1); note >= 0)
            playNote (part, { static_cast<std::int8_t> (note), false, false });

    std::array<float, numDrums> wantedDrums {};
    for (std::size_t i = 0; i < wantedDrums.size(); ++i)
        wantedDrums[i] = loudness (settings.drums[i].level);
    std::array<float, numParts> wantedFaders {}, wantedEchoes {}, wantedRooms {}, loudest {};
    for (std::size_t i = 0; i < wantedFaders.size(); ++i)
    {
        wantedFaders[i] = loudness (settings.channels[i].level);
        wantedEchoes[i] = loudness (settings.channels[i].echo);
        wantedRooms[i] = loudness (settings.channels[i].room);
    }
    const auto wantedVolume = loudness (settings.volume);
    constexpr std::array<float, numDrums> pan { 0.0f, 0.0f, 0.0f, 0.18f, 0.12f, -0.25f };
    const auto move = [this] (float& value, float target) { value += smoothing * (target - value); };

    for (int n = 0; n < numSamples; ++n)
    {
        if (playing && untilNextStep <= 0.0 && step == 0 && ! startBar())
        {
            // The end of the track. The last sounds ring out, and it's back at the beginning.
            playing = false;
            shouldPlay = false;
            bar = 0;
            shownStep.store (-1, std::memory_order_relaxed);
            show (0, { -1, -1, -1, -1 });
        }
        if (playing)
        {
            if (untilNextStep <= 0.0)
                startStep();
            untilNextStep -= 1.0;
        }

        std::array<Stereo, numParts> parts;
        for (std::size_t i = 0; i < drumVoices.size(); ++i)
        {
            move (drumLevels[i], wantedDrums[i]);
            const auto sound = drumVoices[i].next();
            parts[drumPart].left += drumLevels[i] * (1.0f - pan[i]) * sound.left;
            parts[drumPart].right += drumLevels[i] * (1.0f + pan[i]) * sound.right;
        }
        const auto low = bass.next();
        parts[bassPart] = bassStages.process ({ low, low }, settings.bass.drive, settings.bass.chorus);
        parts[leadPart] = leadStages.process (lead.next(), settings.lead.drive, settings.lead.chorus);
        parts[samplerPart] = sampler.next();

        move (volume, wantedVolume);
        move (pump, settings.pump);
        const auto pumped = pumpGain();
        Stereo mix, toEcho, toRoom;
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            move (faders[i], wantedFaders[i]);
            move (echoSends[i], wantedEchoes[i]);
            move (roomSends[i], wantedRooms[i]);
            const auto toned = tones[i].process (parts[i], settings.channels[i]);
            const auto gain = faders[i] * (i == drumPart ? 1.0f : pumped);
            const Stereo out { gain * toned.left, gain * toned.right };
            mix.left += out.left;
            mix.right += out.right;
            toEcho.left += echoSends[i] * out.left;
            toEcho.right += echoSends[i] * out.right;
            toRoom.left += roomSends[i] * out.left;
            toRoom.right += roomSends[i] * out.right;
            loudest[i] = std::max ({ loudest[i], std::abs (out.left), std::abs (out.right) });
        }
        const auto echoes = echo.process (toEcho);
        const auto tail = room.process (toRoom);

        const auto out = limiter.process ({ volume * (mix.left + echoes.left + tail.left), volume * (mix.right + echoes.right + tail.right) });
        left[n] = out.left;
        right[n] = out.right;
    }
    for (std::size_t i = 0; i < loudest.size(); ++i)
        if (loudest[i] > peaks[i].load (std::memory_order_relaxed))
            peaks[i].store (loudest[i]);
}
} // namespace house
