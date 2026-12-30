#include "PathView.h"

#include "Parts.h"

using namespace look;

namespace
{
constexpr std::array<const char*, PathView::numPages> pageNames { "Beat", "Bass", "Lead", "Sample", "Shape", "Finish" };
constexpr std::array<const char*, PathView::numPages> titles { "Pick a beat", "Add a bassline", "Add some chords", "Drop in a sample", "Give it a shape", "Balance it and save it" };
constexpr std::array<const char*, PathView::numPages> hints {
    "Press Play, then try the pads. Each one comes in at the next bar. Pressing the lit pad turns it off.",
    "It plays along with your beat. Turn the big knobs to change how it sounds.",
    "Pick the one you like, or press the lit pad to leave the chords out.",
    "This is a built-in voice. Open the machine to load a sound of your own.",
    "This makes a whole track out of your loops, with the ones you picked in the choruses.",
    "Listen all the way through. If something sticks out, turn it down."
};
} // namespace

PathView::PathView (Studio& s) : kits ({ "707", "808", "909" }, parts::all[house::drumPart].light), studio (s)
{
    kits.onChoose = [this] (int kit)
    {
        studio.beginChange();
        studio.change ([kit] (house::Settings& settings) { settings.kit = kit; });
    };
    addChildComponent (kits);
    for (int i = 0; i < numPages; ++i)
    {
        auto* b = steps.add (new juce::TextButton (juce::String (i + 1) + ". " + pageNames[static_cast<std::size_t> (i)]));
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff0a4547));
        b->setColour (juce::TextButton::buttonOnColourId, paper);
        b->onClick = [this, i] { show (i); };
    }
    for (std::size_t i = 0; i < house::shapes.size(); ++i)
    {
        auto* b = shapes.add (new juce::TextButton (house::shapes[i].name));
        b->onClick = [this, i]
        {
            studio.beginChange();
            studio.change ([i] (house::Settings& settings) { settings.song = house::makeSong (static_cast<int> (i), settings); });
            studio.setPlaysTrack (true);
        };
    }
    next.setColour (juce::TextButton::buttonColourId, amber);
    next.setColour (juce::TextButton::textColourOffId, ink);
    save.setColour (juce::TextButton::buttonColourId, amber);
    save.setColour (juce::TextButton::textColourOffId, ink);
    play.setColour (juce::TextButton::buttonOnColourId, go);

    back.onClick = [this] { show (page - 1); };
    next.onClick = [this] { if (page + 1 < numPages) show (page + 1); else onClose(); };
    surprise.onClick = [this]
    {
        const auto part = static_cast<house::Part> (page);
        studio.beginChange();
        studio.change ([part] (house::Settings& settings)
        {
            house::surprise (settings, part, settings.loop[part], static_cast<std::uint32_t> (juce::Random::getSystemRandom().nextInt()));
            settings.on[part] = true;
        });
    };
    machine.onClick = [this] { onOpenMachine (static_cast<house::Part> (page)); };
    close.onClick = [this] { onClose(); };
    play.onClick = [this] { studio.togglePlay(); };
    save.onClick = [this] { onExport(); };
    for (auto* list : { &steps, &shapes })
        for (auto* b : *list)
            addChildComponent (b);
    for (auto* b : { &back, &next, &surprise, &machine, &close, &play, &save })
        addChildComponent (b);
    for (auto* c : getChildren())
        c->setMouseClickGrabsKeyboardFocus (false);
    show (0);
}

void PathView::restart()
{
    furthest = 0;
    studio.beginChange();
    studio.change ([] (house::Settings& s) { s.on = { true, false, false, false }; });
    show (0);
}

void PathView::say (const juce::String& text)
{
    message = text;
    repaint();
}

juce::Rectangle<int> PathView::panel() const { return getLocalBounds().reduced (24).withTrimmedTop (122); }

void PathView::show (int p)
{
    page = juce::jlimit (0, numPages - 1, p);
    knobs.clear();
    pads.clear();
    const auto addKnob = [this] (const parts::Knob& k, const char* name, const parts::Part& look, juce::Colour lettering)
    { addAndMakeVisible (knobs.add (new Control (studio, Control::Kind::knob, name, k.help, look.light, lettering, k.value))); };

    if (isPart())
    {
        const auto part = static_cast<house::Part> (page);
        const auto& look = parts::of (part);
        for (int loop = 0; loop < house::numLoops; ++loop)
        {
            auto* pad = pads.add (new Pad (look.loops[static_cast<std::size_t> (loop)], look.light));
            pad->onClick = [this, part, loop] { studio.pressPad (part, loop); };
            addAndMakeVisible (pad);
        }
        const auto all = parts::knobsOf (part);
        if (part == house::drumPart)
            addKnob ({ {}, "Straight to the left, more shuffle to the right", [] (house::Settings& v) -> float& { return v.swing; } }, "Swing", look, look.lettering);
        else
            addKnob (all[0], all[0].name, look, look.lettering);
        addKnob (all[1], all[1].name, look, look.lettering);
        const auto level = parts::levelOf (part);
        addKnob (level, level.name, look, look.lettering);
        studio.setPlaysTrack (false);
    }
    for (; furthest < juce::jmin (page, house::numParts - 1); ++furthest)
        studio.change ([part = static_cast<std::size_t> (furthest + 1)] (house::Settings& v) { v.on[part] = true; });
    if (page == numPages - 1)
        for (std::size_t i = 0; i < parts::all.size(); ++i)
            addKnob (parts::levelOf (static_cast<house::Part> (i)), parts::all[i].name, parts::all[i], juce::Colours::white);
    if (! isPart())
        studio.setPlaysTrack (true);

    for (int i = 0; i < steps.size(); ++i)
    {
        steps[i]->setToggleState (i == page, juce::dontSendNotification);
        steps[i]->setVisible (true);
    }
    for (auto* b : shapes)
        b->setVisible (page == numPages - 2);
    kits.setVisible (page == house::drumPart);
    back.setVisible (page > 0);
    surprise.setVisible (isPart());
    machine.setVisible (isPart());
    save.setVisible (page == numPages - 1);
    close.setVisible (true);
    play.setVisible (true);
    next.setVisible (true);
    next.setButtonText (page + 1 < numPages ? juce::String ("Next: ") + pageNames[static_cast<std::size_t> (page + 1)] : juce::String ("Go to the controller"));
    resized();
    refresh (false);
    repaint();
}

void PathView::refresh (bool blink)
{
    for (auto* k : knobs)
        k->refresh();
    if (isPart())
        for (int i = 0; i < pads.size(); ++i)
            pads[i]->setState (Pad::stateOf (studio, static_cast<house::Part> (page), i), blink);
    for (int i = 0; i < shapes.size(); ++i)
        shapes[i]->setToggleState (studio.settings().song == house::makeSong (i, studio.settings()), juce::dontSendNotification);
    kits.choose (studio.settings().kit);
    const auto isPlaying = studio.engine.isPlaying();
    play.setButtonText (isPlaying ? "Stop" : "Play");
    play.setToggleState (isPlaying, juce::dontSendNotification);
}

void PathView::paint (juce::Graphics& g)
{
    g.fillAll (table);
    g.setColour (paper);
    g.setFont (font (34.0f));
    g.drawText ("Make a new track", 24, 18, 500, 44, juce::Justification::centredLeft);
    g.setFont (font (20.0f));
    g.drawText (message, 540, 18, 600, 44, juce::Justification::centredRight);

    const auto box = panel().toFloat();
    const auto& look = isPart() ? parts::of (static_cast<house::Part> (page)) : parts::all[2];
    const auto top = isPart() ? look.top : juce::Colour (0xff3a3d40), bottom = isPart() ? look.bottom : juce::Colour (0xff26282a);
    const auto lettering = isPart() ? look.lettering : juce::Colours::white;
    drawPanel (g, box, top, bottom, 10.0f);
    for (const auto corner : { box.reduced (14.0f).getTopLeft(), box.reduced (14.0f).getTopRight(), box.reduced (14.0f).getBottomLeft(), box.reduced (14.0f).getBottomRight() })
        drawScrew (g, corner);
    g.setColour (lettering);
    g.setFont (font (32.0f));
    g.drawText (titles[static_cast<std::size_t> (page)], box.reduced (36.0f, 20.0f).withHeight (38.0f), juce::Justification::centredLeft);
    g.setFont (font (20.0f));
    g.drawText (hints[static_cast<std::size_t> (page)], box.reduced (36.0f, 60.0f).withHeight (26.0f), juce::Justification::centredLeft);

    if (page == numPages - 2)
        for (int i = 0; i < shapes.size(); ++i)
        {
            // A small picture of the track under each name
            const auto area = shapes[i]->getBounds().translated (0, shapes[i]->getHeight() + 10).withHeight (120).toFloat();
            const auto song = house::makeSong (i, studio.settings());
            drawLcd (g, area);
            const auto inside = area.reduced (8.0f);
            for (std::size_t part = 0; part < song.size(); ++part)
                for (std::size_t bar = 0; bar < song[part].size(); ++bar)
                    if (song[part][bar] >= 0)
                    {
                        g.setColour (parts::all[part].light);
                        const auto w = inside.getWidth() / static_cast<float> (house::numBars), h = inside.getHeight() / static_cast<float> (house::numParts);
                        g.fillRect (inside.getX() + w * static_cast<float> (bar), inside.getY() + h * static_cast<float> (part) + 2.0f, w + 0.3f, h - 4.0f);
                    }
            g.setColour (juce::Colours::white);
            g.setFont (font (18.0f));
            g.drawFittedText (house::shapes[static_cast<std::size_t> (i)].description, area.toNearestInt().translated (0, 126).withHeight (44), juce::Justification::centredTop, 2);
        }
}

void PathView::resized()
{
    if (getWidth() == 0)
        return;
    auto top = getLocalBounds().reduced (24, 0);
    close.setBounds (top.getRight() - 100, 20, 100, 40);
    const auto row = top.withY (78).withHeight (52);
    for (int i = 0; i < steps.size(); ++i)
        steps[i]->setBounds (row.getX() + row.getWidth() * i / numPages, row.getY(), row.getWidth() / numPages - 8, row.getHeight());

    auto inside = panel().reduced (36, 24);
    auto bottom = inside.removeFromBottom (54);
    play.setBounds (bottom.removeFromLeft (120));
    bottom.removeFromLeft (12);
    back.setBounds (bottom.removeFromLeft (page > 0 ? 100 : 0));
    bottom.removeFromLeft (page > 0 ? 12 : 0);
    surprise.setBounds (bottom.removeFromLeft (150));
    bottom.removeFromLeft (12);
    machine.setBounds (bottom.removeFromLeft (180));
    next.setBounds (bottom.removeFromRight (230));
    inside.removeFromTop (80);
    inside.removeFromBottom (24);

    if (page == numPages - 2)
        for (int i = 0; i < shapes.size(); ++i)
            shapes[i]->setBounds (inside.getX() + inside.getWidth() * i / shapes.size(), inside.getY() + 20, inside.getWidth() / shapes.size() - 20, 54);
    if (page == numPages - 1)
        save.setBounds (inside.removeFromBottom (58).withSizeKeepingCentre (260, 54));

    auto left = inside.removeFromLeft (isPart() ? inside.getWidth() / 2 - 20 : 0);
    for (int i = 0; i < pads.size(); ++i)
        pads[i]->setBounds (left.getX() + (i % 2) * left.getWidth() / 2, left.getY() + (i / 2) * left.getHeight() / 2, left.getWidth() / 2 - 12, left.getHeight() / 2 - 12);
    if (isPart())
        inside.removeFromLeft (20);
    if (page == house::drumPart)
        kits.setBounds (inside.removeFromTop (80).withSizeKeepingCentre (330, 54));
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (inside.getX() + inside.getWidth() * i / knobs.size(), inside.getY(), inside.getWidth() / knobs.size(), inside.getHeight());
    for (auto* k : knobs)
        k->setBounds (k->getBounds().withSizeKeepingCentre (130, 150));
}
