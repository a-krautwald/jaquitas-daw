#include "MachineView.h"

#include "Parts.h"
#include "engine/Drums.h"

using namespace look;
using house::Settings;

namespace
{
constexpr int nameWidth = 116, headerHeight = 98, rowKnobWidth = 46, loadWidth = 54, plateWidth = 158, loopsWidth = 184;
constexpr int accentRow = house::numNotes, slideRow = house::numNotes + 1;
constexpr std::array<const char*, house::numNotes> noteNames { "A", "B", "C", "D", "E", "F", "G", "A high" };
} // namespace

MachineView::MachineView (Studio& s, house::Part p)
    : part (p), loops ({ "1", "2", "3", "4" }, parts::of (p).light), studio (s), backdrop ([this] (juce::Graphics& g) { paintBackdrop (g); })
{
    addAndMakeVisible (backdrop);
    loops.onChoose = [this] (int chosen) { change ([this, chosen] (Settings& v) { v.loop[part] = chosen; v.on[part] = true; }); };
    surprise.setTooltip ("Makes up a new loop. Undo brings the old one back");
    surprise.onClick = [this]
    {
        change ([this] (Settings& v) { house::surprise (v, part, loop(), static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt())); });
    };
    clear.setTooltip ("Empties this loop");
    clear.onClick = [this] { change ([this] (Settings& v) { house::clear (v, part, loop()); }); };

    for (const auto& k : parts::knobsOf (part))
        addAndMakeVisible (knobs.add (new Control (studio, k, machine().knob, machine().lettering)));

    if (part == house::bassPart || part == house::leadPart)
        for (auto* k : knobs)
            k->onTry = [this] { studio.engine.tryNote (part, 0); };

    grid.begin = [this] { studio.beginChange(); };
    if (part == house::drumPart)
        setUpDrums();
    else
        setUpNotes();
    if (part == house::samplerPart)
    {
        load.onClick = [this] { onLoadSample ({}); };
        original.onClick = [this] { studio.removeSamplerSound(); };
        addAndMakeVisible (load);
        addChildComponent (original);
        trim.setTooltip ("Pick other beats from the same song");
        trim.onClick = [this] { onTrim(); };
        addChildComponent (trim);
        display = std::make_unique<Wave> (studio);
        addAndMakeVisible (*display);
    }

    for (auto* c : std::initializer_list<juce::Component*> { &grid, &loops, &surprise, &clear, kinds.get(), modes.get(), pages.get() })
        if (c != nullptr)
            addAndMakeVisible (c);
    for (auto* c : getChildren())
        c->setMouseClickGrabsKeyboardFocus (false);
    refresh();
}

void MachineView::change (const std::function<void (Settings&)>& how)
{
    studio.beginChange();
    studio.change (how);
}

void MachineView::setUpDrums()
{
    kinds = std::make_unique<Switch> (juce::StringArray { "707", "808", "909" }, parts::of (part).light);
    kinds->onChoose = [this] (int kit) { change ([kit] (Settings& v) { v.kit = kit; }); };

    grid.numRows = house::numDrums;
    grid.setTooltip ("Click or drag to light up steps. Right-click for a louder hit");
    grid.get = [this] (int row, int step) { return static_cast<int> (studio.settings().drumLoops[static_cast<std::size_t> (loop())].hits[static_cast<std::size_t> (row)][static_cast<std::size_t> (step)]); };
    grid.set = [this] (int row, int step, int value)
    {
        studio.change ([&] (Settings& v) { v.drumLoops[static_cast<std::size_t> (loop())].hits[static_cast<std::size_t> (row)][static_cast<std::size_t> (step)] = static_cast<house::Hit> (value); });
        if (value > 0 && ! studio.engine.isPlaying())
            studio.engine.tryDrum (static_cast<house::Drum> (row));
    };

    for (int d = 0; d < house::numDrums; ++d)
    {
        const auto drum = static_cast<house::Drum> (d);
        const auto row = static_cast<std::size_t> (d);
        auto* name = names.add (new juce::TextButton());
        name->setTooltip ("Hear it");
        name->setTriggeredOnMouseDown (true);
        name->onClick = [this, drum] { studio.engine.tryDrum (drum); };
        auto* loader = loads.add (new juce::TextButton());
        loader->onClick = [this, drum, row]
        {
            if (studio.project().samples[row] != nullptr)
                studio.removeSample (drum);
            else
                onLoadSample (drum);
        };
        addAndMakeVisible (name);
        addAndMakeVisible (loader);
        const auto add = [&] (const char* knob, Control::Value value, bool isPitch = false)
        {
            const auto help = juce::String (knob) + " of the " + juce::String (house::nameOf (house::kit909, drum)).toLowerCase();
            auto* c = rowKnobs.add (new Control (studio, { knob, help, std::move (value), isPitch }, machine().knob, ink, false));
            c->onTry = [this, drum] { studio.engine.tryDrum (drum); };
            addAndMakeVisible (c);
        };
        add ("Volume", [row] (Settings& v) -> float& { return v.drums[row].level; });
        add ("Pitch", [row] (Settings& v) -> float& { return v.drums[row].tune; }, true);
        add ("Length", [row] (Settings& v) -> float& { return v.drums[row].length; });
    }
}

void MachineView::setUpNotes()
{
    const auto p = static_cast<std::size_t> (part);
    if (part != house::samplerPart)
    {
        pages = std::make_unique<Switch> (juce::StringArray { "Steps", "Sound" }, parts::of (part).light);
        pages->onChoose = [this] (int page) { showPanel (page == 1); };
        panel = std::make_unique<SoundPanel> (studio, part, machine());
        addChildComponent (*panel);
        pages->choose (0);
    }
    if (part == house::leadPart)
    {
        modes = std::make_unique<Switch> (juce::StringArray { "Notes", "Chords" }, parts::of (part).light);
        modes->onChoose = [this] (int mode) { change ([mode] (Settings& v) { v.lead.chords = mode == 1; }); };
    }
    if (part == house::samplerPart)
    {
        modes = std::make_unique<Switch> (juce::StringArray { "Notes", "Chops" }, parts::of (part).light);
        modes->onChoose = [this] (int mode) { change ([mode] (Settings& v) { v.sampler.chops = mode == 1; }); };
    }

    // High notes at the top, then a row for accents, and one for slides on the bass
    grid.gap = 4;
    grid.numRows = part == house::bassPart ? slideRow + 1 : accentRow + 1;
    grid.setTooltip ("Click to place a note. Every note here is in the same key, so none of them can be wrong");
    grid.get = [this, p] (int row, int step)
    {
        const auto& note = studio.settings().noteLoops[p][static_cast<std::size_t> (loop())][static_cast<std::size_t> (step)];
        return row == accentRow ? (note.accent ? 1 : 0) : row == slideRow ? (note.slide ? 1 : 0) : note.note != house::numNotes - 1 - row ? 0 : note.accent ? 2 : 1;
    };
    grid.set = [this, p] (int row, int step, int value)
    {
        const auto note = static_cast<std::int8_t> (house::numNotes - 1 - row);
        studio.change ([&] (Settings& v)
        {
            auto& s = v.noteLoops[p][static_cast<std::size_t> (loop())][static_cast<std::size_t> (step)];
            if (row >= accentRow)
            {
                if (s.note >= 0) // there's nothing to accent in a rest
                    (row == accentRow ? s.accent : s.slide) = value > 0;
            }
            else if (value > 0)
            {
                s.note = note;
                s.accent = value == 2 || s.accent;
            }
            else if (s.note == note)
                s = {};
        });
        if (value > 0 && row < accentRow && ! studio.engine.isPlaying())
            studio.engine.tryNote (part, note);
    };
    for (int row = 0; row < grid.numRows; ++row)
    {
        auto* name = names.add (new juce::TextButton());
        if (row < accentRow)
        {
            name->setTriggeredOnMouseDown (true);
            name->onClick = [this, row] { studio.engine.tryNote (part, house::numNotes - 1 - row); };
            name->setTooltip ("Hear it");
        }
        else
            name->setTooltip (row == accentRow ? "Makes a note stand out" : "Glides here from the note before");
        addAndMakeVisible (name);
    }
}

void MachineView::showPanel (bool isShown)
{
    pages->choose (isShown ? 1 : 0);
    panel->setVisible (isShown);
    grid.setVisible (! isShown);
    for (auto* n : names)
        n->setVisible (! isShown);
    for (auto* k : knobs) // they're all on the panel too
        k->setVisible (! isShown);
    backdrop.repaint();
    refresh();
}

void MachineView::showSamples()
{
    const auto& s = studio.settings();
    if (part == house::drumPart)
        for (int d = 0; d < house::numDrums; ++d)
        {
            const auto& own = studio.project().samples[static_cast<std::size_t> (d)];
            names[d]->setButtonText (own != nullptr ? juce::File::createFileWithoutCheckingPath (juce::String (juce::CharPointer_UTF8 (own->name.c_str()))).getFileNameWithoutExtension()
                                                    : juce::String (house::nameOf (static_cast<house::Kit> (s.kit), static_cast<house::Drum> (d))));
            loads[d]->setButtonText (own != nullptr ? "Reset" : "Load");
            loads[d]->setTooltip (own != nullptr ? "Go back to the kit's own sound" : "Use a sound of your own. You can also drop a file here");
        }
    else
        for (int row = 0; row < names.size(); ++row)
            names[row]->setButtonText (row == accentRow ? juce::String ("Accent") : row == slideRow ? juce::String ("Slide")
                                       : part == house::samplerPart && s.sampler.chops ? "Chop " + juce::String (house::numNotes - row)
                                                                                      : juce::String (noteNames[static_cast<std::size_t> (house::numNotes - 1 - row)]));
    if (part == house::samplerPart)
    {
        const auto& own = studio.project().samplerSound;
        const auto name = own != nullptr ? juce::String (juce::CharPointer_UTF8 (own->name.c_str())) : juce::String();
        original.setVisible (own != nullptr);
        load.setButtonText (own != nullptr ? name : juce::String ("Load a sound"));
        load.setTooltip ("Cut a loop out of a song, or use a sound of your own. You can also drop a file here");
        if (const auto isShown = own != nullptr && canTrim && canTrim(); isShown != trim.isVisible())
        {
            trim.setVisible (isShown);
            resized();
        }
        // A loop plays along by itself, and its steps say when.
        modes->buttons[0]->setButtonText (own != nullptr && own->isLoop() ? "Loop" : "Notes");
    }
}

void MachineView::refresh()
{
    const auto& s = studio.settings();
    loops.choose (loop());
    if (kinds != nullptr)
        kinds->choose (s.kit);
    if (modes != nullptr)
        modes->choose ((part == house::leadPart ? s.lead.chords : s.sampler.chops) ? 1 : 0);
    dress();
    for (auto* list : { &knobs, &rowKnobs })
        for (auto* k : *list)
            k->refresh();
    showSamples();
    const auto isHeard = studio.engine.currentBar().loops[static_cast<std::size_t> (part)] == loop();
    grid.refresh (isHeard ? studio.engine.currentStep() : -1);
    if (display != nullptr)
        display->refresh();
    if (panel != nullptr && panel->isVisible())
        panel->refresh();
}

//==============================================================================
bool MachineView::isInterestedInFileDrag (const juce::StringArray&) { return part == house::drumPart || part == house::samplerPart; }

void MachineView::filesDropped (const juce::StringArray& files, int, int y)
{
    if (files.isEmpty())
        return;
    if (part == house::samplerPart)
        return onDrop ({}, juce::File (files[0]));
    const auto row = (y - grid.getY()) * house::numDrums / juce::jmax (1, grid.getHeight());
    onDrop (static_cast<house::Drum> (juce::jlimit (0, house::numDrums - 1, row)), juce::File (files[0]));
}

void MachineView::dress()
{
    if (std::exchange (dressedAs, studio.settings().kit) == studio.settings().kit && grid.lamp != juce::Colour())
        return;
    const auto& m = machine();
    grid.keys = m.keys;
    grid.lamp = m.lamp;
    grid.lettering = m.lettering;
    for (auto* list : { &knobs, &rowKnobs })
        for (auto* k : *list)
            k->setLook (m.knob, m.lettering);
    grid.repaint();
    backdrop.repaint();
}

void MachineView::paintBackdrop (juce::Graphics& g) const
{
    const auto& m = machine();
    auto box = getLocalBounds().toFloat().withTrimmedBottom (8.0f);
    if (m.hasWood)
    {
        drawPlate (g, box, juce::Colour (0xff2c1408), juce::Colour (0xff2c1408), 4.0f);
        drawWood (g, box.removeFromLeft (15.0f));
        drawWood (g, box.removeFromRight (15.0f));
    }
    drawPlate (g, box, m.top, m.bottom, m.hasWood ? 1.0f : 7.0f, 1.3f);

    // The stripe under the knobs, and the name of the machine
    const auto stripe = box.withTop (static_cast<float> (headerHeight) + 6.0f).withHeight (3.0f).reduced (14.0f, 0.0f);
    g.setColour (m.trim);
    g.fillRect (stripe);
    if (m.hasWood)
    {
        g.setColour (juce::Colour (0xff3a6fc4));
        g.fillRect (stripe.translated (0.0f, 4.0f));
    }
    const auto plate = juce::Rectangle<float> (26.0f, 18.0f, static_cast<float> (plateWidth) - 14.0f, 72.0f);
    g.setColour (m.lettering);
    g.setFont (wide (23.0f));
    g.drawText (m.model, plate.withHeight (30.0f), juce::Justification::centredLeft, false);
    g.setFont (font (15.0f).withExtraKerningFactor (0.06f));
    g.drawText (juce::String (m.kind).toUpperCase(), plate.withTrimmedTop (32.0f).withHeight (18.0f), juce::Justification::centredLeft, false);
    g.setColour (m.trim);
    g.fillRect (plate.withTrimmedTop (55.0f).withSize (46.0f, 4.0f));

    g.setColour (m.lettering);
    g.setFont (font (14.0f).withExtraKerningFactor (0.05f));
    const auto over = [&g] (const juce::Component& c, const char* text) { g.drawText (text, c.getBounds().translated (0, -17).withHeight (16).expanded (10, 0), juce::Justification::centred, false); };
    over (loops, "LOOP");
    if (kinds != nullptr)
        over (*kinds, "KIT");
    if (pages != nullptr)
        over (*pages, "SHOWS");
    if (modes != nullptr)
        over (*modes, "PLAYS");
    if (part == house::drumPart)
        for (int i = 0; i < 3; ++i)
            over (*rowKnobs[i], std::array { "LEVEL", "PITCH", "LENGTH" }[static_cast<std::size_t> (i)]);

    // A shallow tray for the keys
    g.setColour (juce::Colours::black.withAlpha (m.lettering.getPerceivedBrightness() > 0.5f ? 0.26f : 0.10f));
    if (grid.isVisible())
        g.fillRoundedRectangle (grid.getBounds().withTrimmedTop (StepGrid::lightsHeight).toFloat().expanded (6.0f), 5.0f);
    if (display != nullptr)
        drawGlass (g, display->getBounds().toFloat(), 3.0f);
    if (! m.hasWood)
        for (const auto corner : { box.reduced (11.0f).getTopLeft(), box.reduced (11.0f).getTopRight(), box.reduced (11.0f).getBottomLeft(), box.reduced (11.0f).getBottomRight() })
            drawBolt (g, corner, 4.5f);
}

void MachineView::Wave::refresh()
{
    const auto& own = studio.project().samplerSound;
    const auto& now = own != nullptr ? own : studio.engine.builtInVoice();
    const auto& s = studio.settings().sampler;
    if (getWidth() == 0 || (now == sample && s == sound))
        return;
    sound = s;
    if (now != sample)
    {
        sample = now;
        peaks.assign (static_cast<std::size_t> (juce::jmax (1, getWidth() / 2)), 0.0f);
        for (std::size_t i = 0; i < sample->left.size(); ++i)
        {
            auto& peak = peaks[i * peaks.size() / sample->left.size()];
            peak = juce::jmax (peak, std::abs (sample->left[i]));
        }
        if (const auto loudest = *std::max_element (peaks.begin(), peaks.end()); loudest > 0.0f)
            for (auto& p : peaks)
                p /= loudest;
    }
    repaint();
}

void MachineView::Wave::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (5.0f, 4.0f);
    // A loop has a little more than its beats, and starts on one of the steps.
    const auto beats = sample != nullptr ? sample->numBeats() : 0;
    const auto size = sample != nullptr ? static_cast<double> (sample->left.size()) : 1.0;
    const auto placeOf = [&] (float share)
    {
        const auto at = static_cast<double> (share) * beats;
        const auto beat = static_cast<std::size_t> (juce::jlimit (0, beats - 1, static_cast<int> (at)));
        return static_cast<float> ((sample->beats[beat] + (at - static_cast<double> (beat)) * (sample->beats[beat + 1] - sample->beats[beat])) / size);
    };
    const auto steps = static_cast<float> (beats * house::stepsInBeat);
    const auto start = beats > 0 ? std::floor (sound.start * (steps - 1.0f) + 0.5f) / steps : 0.95f * sound.start;
    const auto from = beats > 0 ? placeOf (sound.chops ? start : 0.0f) : start;
    const auto to = beats > 0 ? placeOf (1.0f) : sound.chops ? 1.0f : from + (1.0f - from) * sound.length;
    const auto w = r.getWidth() / static_cast<float> (juce::jmax<std::size_t> (1, peaks.size()));
    const auto light = juce::Colour (0xffff6f9b);
    for (std::size_t i = 0; i < peaks.size(); ++i)
    {
        const auto x = (static_cast<float> (i) + 0.5f) / static_cast<float> (peaks.size());
        g.setColour (x >= from && x <= to ? light : light.withAlpha (0.22f));
        g.fillRect (juce::Rectangle<float> (0.7f * w, juce::jmax (1.0f, peaks[i] * r.getHeight())).withCentre ({ r.getX() + x * r.getWidth(), r.getCentreY() }));
    }
    const auto line = [&] (float x, float alpha, float width)
    {
        g.setColour (juce::Colours::white.withAlpha (alpha));
        g.fillRect (r.getX() + x * r.getWidth(), r.getY(), width, r.getHeight());
    };
    if (sound.chops)
        for (int i = 0; i < house::numNotes; ++i)
        {
            const auto share = start + (1.0f - start) * static_cast<float> (i) / house::numNotes;
            line (beats > 0 ? placeOf (share) : share, 0.6f, 1.0f);
        }
    else if (beats > 0)
    {
        for (int beat = 0; beat <= beats; ++beat)
            line (placeOf (static_cast<float> (beat) / static_cast<float> (beats)), beat % house::beatsInBar == 0 ? 0.6f : 0.22f, 1.0f);
        if (start > 0.0f)
            line (placeOf (start), 1.0f, 2.0f);
    }
    drawReflection (g, getLocalBounds().toFloat(), 3.0f);
}

void MachineView::resized()
{
    backdrop.setBounds (getLocalBounds());
    auto r = getLocalBounds().withTrimmedBottom (8).reduced (26, 0).withTrimmedBottom (14);
    auto header = r.removeFromTop (headerHeight).withTrimmedTop (12);
    header.removeFromLeft (plateWidth);

    auto right = header.removeFromRight (loopsWidth).withTrimmedTop (14);
    loops.setBounds (right.removeFromTop (34));
    right.removeFromTop (3);
    auto below = right.removeFromTop (30);
    clear.setBounds (below.removeFromRight (64));
    surprise.setBounds (below);
    header.removeFromRight (18);

    const auto place = [&header] (Switch* s, int each)
    {
        if (s == nullptr)
            return;
        const auto w = s->buttons.size() * each;
        s->setBounds (header.removeFromLeft (w).withSizeKeepingCentre (w, 40).translated (0, 6));
        header.removeFromLeft (16);
    };
    place (kinds.get(), 58);
    place (pages.get(), 62);
    place (modes.get(), 62);
    if (display != nullptr)
    {
        auto area = header.removeFromLeft (216).withTrimmedBottom (4);
        display->setBounds (area.removeFromTop (44).reduced (4, 2));
        original.setBounds (area.removeFromRight (74).withTrimmedTop (4));
        if (trim.isVisible())
            trim.setBounds (area.removeFromRight (50).withTrimmedTop (4));
        load.setBounds (area.withTrimmedTop (4));
        header.removeFromLeft (12);
    }
    const auto each = juce::jmin (84, header.getWidth() / juce::jmax (1, knobs.size()));
    for (auto* k : knobs)
        k->setBounds (header.removeFromLeft (each).reduced (2, 0).withTrimmedBottom (2));

    r.removeFromTop (part == house::drumPart ? 16 : 14);
    if (panel != nullptr)
        panel->setBounds (r);
    auto left = r.removeFromLeft (nameWidth), end = r.removeFromRight (part == house::drumPart ? 3 * rowKnobWidth + loadWidth + 18 : 0);
    grid.setBounds (r);
    for (int row = 0; row < names.size(); ++row)
    {
        const auto cell = grid.cell (row, 0).translated (0, grid.getY());
        names[row]->setBounds (left.withY (cell.getY()).withHeight (cell.getHeight()).withTrimmedRight (12).expanded (0, 2));
        if (part == house::drumPart)
        {
            const auto line = end.withY (cell.getY()).withHeight (cell.getHeight()).withTrimmedLeft (12);
            for (int k = 0; k < 3; ++k)
                rowKnobs[3 * row + k]->setBounds (juce::Rectangle<int> (line.getX() + k * rowKnobWidth, line.getY(), rowKnobWidth, line.getHeight()).expanded (0, 2));
            loads[row]->setBounds (line.withTrimmedLeft (3 * rowKnobWidth + 6).withSizeKeepingCentre (loadWidth, 32));
        }
    }
}
