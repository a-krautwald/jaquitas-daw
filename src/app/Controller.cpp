#include "Controller.h"

#include "Parts.h"

using namespace look;

Controller::Controller (Studio& s) : jog (s), cue ("Cue", juce::Colour (0xffffa02e)), play ("Play", go), studio (s)
{
    using Settings = house::Settings;
    for (std::size_t i = 0; i < strips.size(); ++i)
    {
        const auto part = static_cast<house::Part> (i);
        const auto& look = parts::of (part);
        auto& strip = strips[i];
        for (const auto& k : parts::mixerOf (part))
            addAndMakeVisible (strip.knobs.add (new Control (studio, Control::Kind::knob, k.name, k.help, look.light, juce::Colours::white, k.value)));
        const auto level = parts::levelOf (part);
        strip.fader = std::make_unique<Control> (studio, Control::Kind::fader, juce::String (look.name) + " volume", level.help, look.light, juce::Colours::white, level.value);
        addAndMakeVisible (*strip.fader);
        addAndMakeVisible (strip.meter);
        for (int loop = 0; loop < house::numLoops; ++loop)
        {
            auto* pad = strip.pads.add (new Pad (look.loops[static_cast<std::size_t> (loop)], look.light));
            pad->onClick = [this, part, loop]
            {
                // Playing along with the pads is for loops. The track has its own.
                if (studio.playsTrack())
                    studio.setPlaysTrack (false);
                studio.pressPad (part, loop);
            };
            addAndMakeVisible (pad);
        }
        strip.edit.setTooltip (juce::String ("Open the machine behind ") + look.name);
        strip.edit.setMouseClickGrabsKeyboardFocus (false);
        strip.edit.onClick = [this, part] { onEdit (part); };
        addAndMakeVisible (strip.edit);
    }

    const auto addMaster = [this] (const char* name, const char* help, Control::Value value)
    { addAndMakeVisible (master.add (new Control (studio, Control::Kind::knob, name, help, look::master, juce::Colours::white, std::move (value)))); };
    addMaster ("Pump", "Ducks everything else at each kick, which makes it breathe", [] (Settings& v) -> float& { return v.pump; });
    addMaster ("Swing", "Straight to the left, more shuffle to the right", [] (Settings& v) -> float& { return v.swing; });
    addMaster ("Master", "The volume of everything", [] (Settings& v) -> float& { return v.volume; });

    cue.setTooltip ("Back to the start of the track (Home)");
    cue.onClick = [this] { studio.cue(); };
    play.setTooltip ("Start or stop (space bar)");
    play.onClick = [this] { studio.togglePlay(); };
    for (auto* c : std::initializer_list<juce::Component*> { &jog, &cue, &play })
        addAndMakeVisible (c);
}

void Controller::refresh (bool blink)
{
    jog.refresh();
    const auto isPlaying = studio.engine.isPlaying();
    play.setToggleState (isPlaying, juce::dontSendNotification);
    play.setButtonText (isPlaying ? "Stop" : "Play");
    for (auto* k : master)
        k->refresh();
    for (std::size_t i = 0; i < strips.size(); ++i)
    {
        auto& strip = strips[i];
        const auto part = static_cast<house::Part> (i);
        strip.fader->refresh();
        for (auto* k : strip.knobs)
            k->refresh();
        for (int loop = 0; loop < strip.pads.size(); ++loop)
            strip.pads[loop]->setState (Pad::stateOf (studio, part, loop), blink);
        strip.meter.push (studio.engine.takePeak (part));
    }
}

juce::Rectangle<int> Controller::stripArea (int i) const
{
    const auto all = getLocalBounds().withTrimmedLeft (226).withTrimmedRight (138);
    return { all.getX() + all.getWidth() * i / house::numParts, 0, all.getWidth() / house::numParts - 10, getHeight() };
}

void Controller::paint (juce::Graphics& g)
{
    for (int i = 0; i < house::numParts; ++i)
    {
        const auto r = stripArea (i);
        const auto& look = parts::of (static_cast<house::Part> (i));
        g.setColour (juce::Colours::black.withAlpha (0.24f));
        g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (look.light);
        g.setFont (font (26.0f));
        g.drawText (look.name, r.reduced (12, 8).withHeight (36), juce::Justification::centredLeft, false);
    }
}

void Controller::resized()
{
    const auto left = getLocalBounds().withWidth (212);
    jog.setBounds (left.withHeight (212));
    const auto rounds = left.withTrimmedTop (232).withHeight (106);
    cue.setBounds (rounds.withWidth (104));
    play.setBounds (rounds.withTrimmedLeft (108));

    for (int i = 0; i < house::numParts; ++i)
    {
        auto& strip = strips[static_cast<std::size_t> (i)];
        auto r = stripArea (i).reduced (12, 8);
        strip.edit.setBounds (r.removeFromTop (36).removeFromRight (62));
        r.removeFromTop (6);
        auto top = r.removeFromTop (196);
        r.removeFromTop (10);
        strip.meter.setBounds (top.removeFromRight (9));
        top.removeFromRight (4);
        strip.fader->setBounds (top.removeFromRight (44));
        for (int k = 0; k < strip.knobs.size(); ++k)
            strip.knobs[k]->setBounds (top.getX() + (k % 2) * top.getWidth() / 2, top.getY() + (k / 2) * 100, top.getWidth() / 2 - 2, 92);
        for (int p = 0; p < strip.pads.size(); ++p)
            strip.pads[p]->setBounds (r.getX() + (p % 2) * (r.getWidth() + 8) / 2, r.getY() + (p / 2) * (r.getHeight() + 8) / 2, (r.getWidth() - 8) / 2, (r.getHeight() - 8) / 2);
    }

    auto right = getLocalBounds().removeFromRight (128);
    master[0]->setBounds (right.removeFromTop (150));
    right.removeFromTop (20);
    for (int i = 1; i < master.size(); ++i)
        master[i]->setBounds (right.removeFromTop (120).withSizeKeepingCentre (90, 104));
}
