#include "SoundPanel.h"

using namespace look;
using house::BassSound;
using house::LeadSound;
using house::Settings;

namespace
{
using Area = juce::Rectangle<float>;
constexpr int titleHeight = 26, displayHeight = 74;

struct WaveChoice
{
    const char* name;
    int wave;
};
const std::array<WaveChoice, BassSound::numWaves> bassWaves { { { "Deep", BassSound::deep }, { "Saw", BassSound::saw }, { "Square", BassSound::square }, { "Triangle", BassSound::triangle } } };
const std::array<WaveChoice, LeadSound::numWaves> leadWaves { { { "Saw", LeadSound::saw }, { "Square", LeadSound::square }, { "Triangle", LeadSound::triangle }, { "Organ", LeadSound::organ }, { "Keys", LeadSound::keys } } };

template <std::size_t N>
juce::StringArray namesOf (const std::array<WaveChoice, N>& choices)
{
    juce::StringArray names;
    for (const auto& c : choices)
        names.add (c.name);
    return names;
}

template <std::size_t N>
int positionOf (const std::array<WaveChoice, N>& choices, int wave)
{
    return static_cast<int> (std::find_if (choices.begin(), choices.end(), [wave] (const WaveChoice& c) { return c.wave == wave; }) - choices.begin());
}

/** A knob that both synths have, for whichever this is. */
#define SHARED(member) [isBass] (Settings& s) -> float& { return isBass ? s.bass.member : s.lead.member; }

std::vector<parts::Knob> knobsOf (int section, house::Part part)
{
    const auto isBass = part == house::bassPart;
    const auto channel = static_cast<std::size_t> (part);
    const auto fat = parts::Knob { "Fat", "Adds a second voice that's a little out of tune, for a thicker sound", SHARED (fat) };
    switch (section)
    {
        case SoundPanel::wave:
            if (isBass)
                return { { "Sub", "Adds a deep tone, an octave below. You need big speakers or headphones to hear it", [] (Settings& s) -> float& { return s.bass.sub; } }, fat };
            return { fat };
        case SoundPanel::filter:
            return { { "Brightness", "Dark to the left, bright to the right", [isBass] (Settings& s) -> float& { return isBass ? s.bass.brightness : s.lead.tone; } },
                     { "Squelch", "Makes it whistle and squelch. Turn it up with Bite", SHARED (squelch) },
                     { "Bite", "How much every note opens up", SHARED (bite) },
                     { "Sweep", "How long the bite lasts: a click to the left, a slow wave to the right", SHARED (sweep) } };
        case SoundPanel::envelope:
            return { { "Attack", "Starts at once, or swells up", SHARED (attack) },
                     { "Length", "How long the note takes to fade, down to where Sustain is", SHARED (length) },
                     { "Sustain", "How much of the note stays while it's held", SHARED (sustain) },
                     { "Release", "How long the sustained part rings afterwards. Turn up Sustain to hear it", SHARED (release) } };
        default:
            return { { "Drive", "Warm to the left, rough to the right", SHARED (drive) },
                     { "Chorus", "Makes it wide and shimmering", SHARED (chorus) },
                     { "Echo", "Repeats that follow the tempo", [channel] (Settings& s) -> float& { return s.channels[channel].echo; } },
                     { "Room", "How far away it sounds", [channel] (Settings& s) -> float& { return s.channels[channel].room; } } };
    }
}
#undef SHARED

/** Two turns of the wave as it leaves the oscillator. */
std::vector<float> drawWave (const Settings& s, bool isBass)
{
    std::vector<float> line (200);
    const auto wave = isBass ? s.bass.wave : s.lead.wave;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        const auto turns = 2.0 * static_cast<double> (i) / static_cast<double> (line.size() - 1), at = turns - std::floor (turns), w = 2.0 * house::pi * at;
        const auto saw = 0.85 * (2.0 * at - 1.0), square = at < 0.5 ? 0.75 : -0.75, triangle = 0.9 * (4.0 * std::abs (at - 0.5) - 1.0);
        auto y = 0.0;
        if (isBass)
        {
            y = wave == BassSound::saw ? saw : wave == BassSound::square ? square : wave == BassSound::triangle ? triangle : 0.45 * (at < 0.5 ? 1.0 : -1.0) + 0.5 * std::sin (w);
            const auto sub = static_cast<double> (s.bass.sub);
            y = (y + 0.7 * sub * std::sin (house::pi * turns)) / (1.0 + 0.7 * sub);
        }
        else
        {
            const auto tone = static_cast<double> (s.lead.tone), bend = 0.6 + 2.2 * tone;
            y = wave == LeadSound::saw ? saw : wave == LeadSound::square ? square : wave == LeadSound::triangle ? triangle
                : wave == LeadSound::organ ? 0.6 * (0.8 * std::sin (w) + 0.55 * std::sin (2.0 * w) + 0.35 * tone * std::sin (3.0 * w) + 0.3 * tone * std::sin (4.0 * w))
                                           : 0.85 * std::sin (w + bend * std::sin (2.0 * w) + 0.35 * bend * std::sin (w));
        }
        line[i] = static_cast<float> (0.5 + 0.5 * juce::jlimit (-1.0, 1.0, y));
    }
    return line;
}

/** How loud a note is over three seconds, with more room for its start. It's the envelope that the engine uses. */
std::vector<float> drawLoudness (const Settings& s, bool isBass)
{
    constexpr double rate = 2000.0;
    const auto isOrgan = ! isBass && s.lead.wave == LeadSound::organ;
    const auto length = isBass ? house::Bass::lengthInSeconds (s.bass.length) : house::Lead::lengthInSeconds (s.lead.length);
    const auto decay = isOrgan ? 1.0 : std::exp (-1.0 / (length * rate));
    house::Envelope e;
    e.setRate (rate);
    if (isBass)
        e.set (s.bass.attack, decay, s.bass.sustain, s.bass.release);
    else
        e.set (s.lead.attack, decay, s.lead.sustain, s.lead.release);
    e.start (1.0, static_cast<int> (15.0 / static_cast<double> (s.bpm) * rate));

    std::vector<float> line (240, 0.0f);
    auto hold = static_cast<int> (length * rate);
    std::size_t next = 1; // starts from nothing
    for (int i = 0; next < line.size(); ++i)
    {
        if (isOrgan && ! e.isRising() && --hold < 0)
            e.fadePluck (1.0 / (0.012 * rate));
        const auto level = static_cast<float> (e.next());
        const auto timeOf = [&line] (std::size_t x) { const auto u = static_cast<double> (x) / static_cast<double> (line.size() - 1); return 3.0 * u * u; };
        for (; next < line.size() && timeOf (next) * rate <= i + 1; ++next)
            line[next] = level;
    }
    return line;
}
} // namespace

SoundPanel::SoundPanel (Studio& s, house::Part p, const parts::Machine& m)
    : studio (s), part (p), machine (m), backdrop ([this] (juce::Graphics& g) { paintBackdrop (g); }), shape (m.lamp), loudness (m.lamp)
{
    const auto isBass = part == house::bassPart;
    const auto light = parts::of (part).light;
    addAndMakeVisible (backdrop);
    addAndMakeVisible (shape);
    addAndMakeVisible (loudness);

    waves = std::make_unique<Switch> (isBass ? namesOf (bassWaves) : namesOf (leadWaves), light, isBass ? 2 : 3);
    waves->onChoose = [this, isBass] (int chosen)
    {
        const auto i = static_cast<std::size_t> (chosen);
        studio.beginChange();
        studio.change ([&] (Settings& v) { (isBass ? v.bass.wave : v.lead.wave) = isBass ? bassWaves[i].wave : leadWaves[i].wave; });
        hear();
    };
    octaves = std::make_unique<Switch> (juce::StringArray { "Low", "Middle", "High" }, light);
    octaves->onChoose = [this, isBass] (int chosen)
    {
        studio.beginChange();
        studio.change ([&] (Settings& v) { (isBass ? v.bass.octave : v.lead.octave) = chosen - 1; });
        hear();
    };
    addAndMakeVisible (*waves);
    addAndMakeVisible (*octaves);

    for (int section = 0; section < numSections; ++section)
        for (const auto& k : knobsOf (section, part))
        {
            auto* c = controls[static_cast<std::size_t> (section)].add (section == envelope ? new Control (studio, k.name, k, light) : new Control (studio, k, m.knob, m.lettering));
            c->onTry = [this] { hear(); };
            addAndMakeVisible (c);
        }
}

void SoundPanel::hear()
{
    if (! studio.engine.isPlaying())
        studio.engine.tryNote (part, 0);
}

void SoundPanel::refresh()
{
    const auto& s = studio.settings();
    const auto isBass = part == house::bassPart;
    for (auto& section : controls)
        for (auto* c : section)
            c->refresh();
    if (juce::exactlyEqual (shownTempo, s.bpm) && (isBass ? s.bass == shownBass : s.lead == shownLead))
        return;
    shownTempo = s.bpm;
    shownBass = s.bass;
    shownLead = s.lead;
    waves->choose (isBass ? positionOf (bassWaves, s.bass.wave) : positionOf (leadWaves, s.lead.wave));
    octaves->choose ((isBass ? s.bass.octave : s.lead.octave) + 1);
    shape.show (drawWave (s, isBass));
    loudness.show (drawLoudness (s, isBass));
}

juce::Rectangle<int> SoundPanel::area (int section) const
{
    constexpr std::array<int, numSections + 1> edges { 0, 26, 49, 77, 100 };
    const auto i = static_cast<std::size_t> (section);
    constexpr int gap = 14;
    const auto from = (getWidth() + gap) * edges[i] / 100, to = (getWidth() + gap) * edges[i + 1] / 100 - gap;
    return { from, 0, to - from, getHeight() };
}

void SoundPanel::paintBackdrop (juce::Graphics& g) const
{
    const auto isDark = machine.lettering.getPerceivedBrightness() > 0.5f;
    for (int i = 0; i < numSections; ++i)
    {
        const auto r = area (i).toFloat();
        g.setColour (juce::Colours::black.withAlpha (isDark ? 0.26f : 0.09f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (machine.trim);
        g.fillRoundedRectangle (r.withHeight (static_cast<float> (titleHeight)), 4.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (17.0f).withExtraKerningFactor (0.08f));
        g.drawText (std::array { "WAVE", "FILTER", "ENVELOPE", "EFFECTS" }[static_cast<std::size_t> (i)], r.withHeight (static_cast<float> (titleHeight)), juce::Justification::centred, false);
        if (i + 1 < numSections) // the way the sound goes
        {
            juce::Path arrow;
            const auto x = r.getRight() + 3.0f, y = 0.5f * static_cast<float> (titleHeight);
            arrow.addTriangle (x, y - 5.0f, x + 8.0f, y, x, y + 5.0f);
            g.setColour (machine.lettering);
            g.fillPath (arrow);
        }
    }
    for (const auto* display : { &shape, &loudness })
        drawGlass (g, display->getBounds().toFloat(), 3.0f);

    g.setColour (machine.lettering);
    g.setFont (font (14.0f).withExtraKerningFactor (0.05f));
    g.drawText ("OCTAVE", octaves->getBounds().translated (0, -18).withHeight (17), juce::Justification::centred, false);
    for (const auto* c : controls[envelope])
    {
        const auto fader = c->getBounds().toFloat();
        const auto slot = Area (7.0f, fader.getHeight() - 18.0f).withCentre (fader.getCentre());
        for (int m = 0; m <= 10; ++m)
        {
            const auto y = slot.getY() + 7.0f + (slot.getHeight() - 14.0f) * static_cast<float> (m) / 10.0f, w = m % 5 == 0 ? 16.0f : 10.0f;
            g.setColour (machine.lettering.withAlpha (m % 5 == 0 ? 0.75f : 0.35f));
            for (const auto side : { -1.0f, 1.0f })
                g.drawLine (slot.getCentreX() + side * 8.0f, y, slot.getCentreX() + side * (8.0f + w), y, 1.2f);
        }
        drawRecess (g, slot, 3.5f, juce::Colour (0xff050506));
        g.setColour (machine.lettering);
        g.drawText (c->getTitle().toUpperCase(), c->getBounds().withY (c->getBottom()).withHeight (18).expanded (8, 0), juce::Justification::centred, false);
    }
}

void SoundPanel::resized()
{
    backdrop.setBounds (getLocalBounds());
    const auto inside = [this] (int section) { return area (section).withTrimmedTop (titleHeight + 12).withTrimmedBottom (8).reduced (12, 0); };

    auto r = inside (wave);
    shape.setBounds (r.removeFromTop (displayHeight).reduced (3, 3));
    r.removeFromTop (8);
    waves->setBounds (r.removeFromTop (68));
    r.removeFromTop (24);
    octaves->setBounds (r.removeFromTop (34));
    r.removeFromTop (6);
    auto& few = controls[wave];
    for (int i = 0; i < few.size(); ++i)
        few[i]->setBounds (r.getX() + r.getWidth() * i / few.size(), r.getY(), r.getWidth() / few.size(), r.getHeight());

    for (const auto section : { filter, effects })
    {
        const auto all = inside (section);
        auto& four = controls[static_cast<std::size_t> (section)];
        for (int i = 0; i < four.size(); ++i)
            four[i]->setBounds (juce::Rectangle<int> (all.getX() + (i % 2) * all.getWidth() / 2, all.getY() + (i / 2) * all.getHeight() / 2, all.getWidth() / 2, all.getHeight() / 2).withSizeKeepingCentre (96, 116));
    }

    r = inside (envelope);
    loudness.setBounds (r.removeFromTop (displayHeight).reduced (3, 3));
    r.removeFromTop (8);
    r.removeFromBottom (18);
    auto& faders = controls[envelope];
    for (int i = 0; i < faders.size(); ++i)
        faders[i]->setBounds (r.getX() + r.getWidth() * i / faders.size(), r.getY(), r.getWidth() / faders.size(), r.getHeight());
}

void SoundPanel::Trace::show (std::vector<float> newLine)
{
    if (newLine == line)
        return;
    line = std::move (newLine);
    repaint();
}

void SoundPanel::Trace::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (8.0f, 8.0f);
    g.setColour (colour.withAlpha (0.12f));
    for (int i = 0; i <= 4; ++i)
        g.fillRect (r.getX() + r.getWidth() * static_cast<float> (i) / 4.0f, r.getY(), 1.0f, r.getHeight());
    g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f);

    juce::Path path;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        const juce::Point<float> at { r.getX() + r.getWidth() * static_cast<float> (i) / static_cast<float> (line.size() - 1), r.getBottom() - line[i] * r.getHeight() };
        i == 0 ? path.startNewSubPath (at) : path.lineTo (at);
    }
    g.setColour (colour.withAlpha (0.25f));
    g.strokePath (path, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved));
    g.setColour (colour.brighter (0.2f));
    g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));
    drawReflection (g, getLocalBounds().toFloat(), 3.0f);
}
