#include "MachineView.h"

#include "Parts.h"
#include "engine/Drums.h"

using namespace look;
using house::Settings;

namespace
{
constexpr int nameWidth = 128, headerHeight = 44, knobHeight = 86, rowKnobWidth = 48, loadWidth = 58;
constexpr int accentRow = house::numNotes, slideRow = house::numNotes + 1;
constexpr std::array<const char*, house::numNotes> noteNames { "A", "B", "C", "D", "E", "F", "G", "A high" };
} // namespace

MachineView::MachineView (Studio& s, house::Part p)
    : part (p), grid (parts::of (p).light), loops (juce::StringArray (parts::of (p).loops.data(), house::numLoops), parts::of (p).light), studio (s)
{
    const auto& look = parts::of (part);
    for (std::size_t i = 0; i < parts::all.size(); ++i)
    {
        auto* tab = tabs.add (new juce::TextButton (parts::all[i].name));
        tab->setColour (juce::TextButton::buttonOnColourId, parts::all[i].light);
        tab->setToggleState (i == static_cast<std::size_t> (part), juce::dontSendNotification);
        tab->onClick = [this, i] { onSwitch (static_cast<house::Part> (i)); };
        addAndMakeVisible (tab);
    }
    loops.onChoose = [this] (int chosen) { change ([this, chosen] (Settings& v) { v.loop[part] = chosen; v.on[part] = true; }); };
    surprise.setTooltip ("Makes up a new loop. Undo brings the old one back");
    surprise.onClick = [this]
    {
        change ([this] (Settings& v) { house::surprise (v, part, loop(), static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt())); });
    };
    clear.setTooltip ("Empties this loop");
    clear.onClick = [this] { change ([this] (Settings& v) { house::clear (v, part, loop()); }); };
    close.onClick = [this] { onClose(); };

    for (const auto& k : parts::knobsOf (part))
        addAndMakeVisible (knobs.add (new Control (studio, Control::Kind::knob, k.name, k.help, look.light, look.lettering, k.value)));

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
    }

    for (auto* c : std::initializer_list<juce::Component*> { &grid, &loops, &surprise, &clear, &close, kinds.get(), modes.get() })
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

    const auto& light = parts::of (part).light;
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
        const auto add = [&] (const char* knob, Control::Value value)
        {
            auto* c = rowKnobs.add (new Control (studio, Control::Kind::knob, {}, juce::String (knob) + " of the " + juce::String (house::nameOf (house::kit909, drum)).toLowerCase(), light, ink, std::move (value)));
            addAndMakeVisible (c);
        };
        add ("Volume", [row] (Settings& v) -> float& { return v.drums[row].level; });
        add ("Tuning", [row] (Settings& v) -> float& { return v.drums[row].tune; });
        add ("Length", [row] (Settings& v) -> float& { return v.drums[row].length; });
    }
}

void MachineView::setUpNotes()
{
    const auto p = static_cast<std::size_t> (part);
    if (part == house::bassPart)
    {
        kinds = std::make_unique<Switch> (juce::StringArray { "Deep", "Acid" }, parts::of (part).light);
        kinds->onChoose = [this] (int wave) { change ([wave] (Settings& v) { v.bass.wave = wave; }); };
    }
    if (part == house::leadPart)
    {
        kinds = std::make_unique<Switch> (juce::StringArray { "Stab", "Organ", "Keys" }, parts::of (part).light);
        kinds->onChoose = [this] (int wave) { change ([wave] (Settings& v) { v.lead.wave = wave; }); };
        modes = std::make_unique<Switch> (juce::StringArray { "Single notes", "Chords" }, parts::of (part).light);
        modes->onChoose = [this] (int mode) { change ([mode] (Settings& v) { v.lead.chords = mode == 1; }); };
    }
    if (part == house::samplerPart)
    {
        modes = std::make_unique<Switch> (juce::StringArray { "Notes", "Chops" }, parts::of (part).light);
        modes->onChoose = [this] (int mode) { change ([mode] (Settings& v) { v.sampler.chops = mode == 1; }); };
    }

    // High notes at the top, then a row for accents, and one for slides on the bass
    grid.gap = 3;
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
        load.setButtonText (own != nullptr ? name : "Load a sound");
        load.setTooltip ("Use a sound of your own. You can also drop a file here");
    }
}

void MachineView::refresh()
{
    const auto& s = studio.settings();
    loops.choose (loop());
    if (kinds != nullptr)
        kinds->choose (part == house::drumPart ? s.kit : part == house::bassPart ? s.bass.wave : s.lead.wave);
    if (modes != nullptr)
        modes->choose ((part == house::leadPart ? s.lead.chords : s.sampler.chops) ? 1 : 0);
    for (auto* list : { &knobs, &rowKnobs })
        for (auto* k : *list)
            k->refresh();
    showSamples();
    const auto isHeard = studio.engine.currentBar().loops[static_cast<std::size_t> (part)] == loop();
    grid.setStep (isHeard ? studio.engine.currentStep() : -1);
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

void MachineView::paint (juce::Graphics& g)
{
    const auto& look = parts::of (part);
    const auto box = getLocalBounds().toFloat().withTrimmedBottom (6.0f);
    drawPanel (g, box, look.top, look.bottom, 8.0f);
    for (const auto corner : { box.reduced (10.0f).getTopLeft(), box.reduced (10.0f).getTopRight(), box.reduced (10.0f).getBottomLeft(), box.reduced (10.0f).getBottomRight() })
        drawScrew (g, corner);
    g.setColour (look.lettering);
    g.setFont (font (16.0f));
    if (part == house::drumPart)
        for (int i = 0; i < 3; ++i)
            g.drawText (std::array { "Volume", "Tune", "Length" }[static_cast<std::size_t> (i)], rowKnobs[i]->getBounds().withY (grid.getY() - 20).withHeight (18).expanded (4, 0), juce::Justification::centred, false);
}

void MachineView::resized()
{
    auto r = getLocalBounds().withTrimmedBottom (6).reduced (24, 12);
    auto header = r.removeFromTop (headerHeight - 6);
    for (auto* tab : tabs)
        tab->setBounds (header.removeFromLeft (84).withTrimmedRight (4));
    close.setBounds (header.removeFromRight (84));
    header.removeFromRight (12);
    clear.setBounds (header.removeFromRight (74));
    header.removeFromRight (6);
    surprise.setBounds (header.removeFromRight (124));
    header.removeFromRight (24);
    loops.setBounds (header.removeFromRight (340));

    r.removeFromTop (10);
    auto controls = r.removeFromTop (knobHeight);
    if (kinds != nullptr)
    {
        kinds->setBounds (controls.removeFromLeft (kinds->buttons.size() * 74).withSizeKeepingCentre (kinds->buttons.size() * 74, 40));
        controls.removeFromLeft (20);
    }
    if (modes != nullptr)
    {
        modes->setBounds (controls.removeFromLeft (200).withSizeKeepingCentre (200, 40));
        controls.removeFromLeft (20);
    }
    if (part == house::samplerPart)
    {
        load.setBounds (controls.removeFromLeft (190).withSizeKeepingCentre (190, 40));
        controls.removeFromLeft (6);
        original.setBounds (controls.removeFromLeft (130).withSizeKeepingCentre (130, 40));
        controls.removeFromLeft (20);
    }
    for (auto* k : knobs)
        k->setBounds (controls.removeFromLeft (92));

    r.removeFromTop (part == house::drumPart ? 6 : 12);
    if (part == house::drumPart)
        r.removeFromTop (12);
    auto left = r.removeFromLeft (nameWidth), right = r.removeFromRight (part == house::drumPart ? 3 * rowKnobWidth + loadWidth + 16 : 0);
    grid.setBounds (r);
    for (int row = 0; row < names.size(); ++row)
    {
        const auto cell = grid.cell (row, 0).translated (0, grid.getY());
        names[row]->setBounds (left.withY (cell.getY()).withHeight (cell.getHeight() + (part == house::drumPart ? 0 : 1)).withTrimmedRight (8));
        if (part == house::drumPart)
        {
            const auto line = right.withY (cell.getY() - 2).withHeight (cell.getHeight() + 4).withTrimmedLeft (10);
            for (int k = 0; k < 3; ++k)
                rowKnobs[3 * row + k]->setBounds (line.getX() + k * rowKnobWidth, line.getY(), rowKnobWidth, line.getHeight());
            loads[row]->setBounds (line.withTrimmedLeft (3 * rowKnobWidth + 6).reduced (0, 4));
        }
    }
}
