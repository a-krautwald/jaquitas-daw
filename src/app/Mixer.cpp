#include "Mixer.h"

using namespace look;

Mixer::Mixer (Studio& s) : studio (s), backdrop ([this] (juce::Graphics& g) { paintBackdrop (g); })
{
    using Settings = house::Settings;
    addAndMakeVisible (backdrop);
    for (std::size_t i = 0; i < strips.size(); ++i)
    {
        const auto part = static_cast<house::Part> (i);
        const auto light = parts::of (part).light;
        auto& strip = strips[i];
        for (const auto& k : parts::mixerOf (part))
        {
            Knob knob;
            if (juce::String (k.name) == "Filter") // the one to play with
                knob = { juce::Colour (0xff17181a), light.withMultipliedBrightness (0.75f).withMultipliedSaturation (0.85f), juce::Colours::white, knob.marks };
            addAndMakeVisible (strip.knobs.add (new Control (studio, k, knob, silk)));
        }
        strip.fader = std::make_unique<Control> (studio, juce::String (parts::of (part).name) + " volume", parts::levelOf (part), light);
        addAndMakeVisible (*strip.fader);
        addAndMakeVisible (strip.meter);
        for (int loop = 0; loop < house::numLoops; ++loop)
        {
            auto* pad = strip.pads.add (new Pad (studio, part, loop));
            pad->onClick = [this, part, loop]
            {
                // Playing along with the pads is for loops. The track has its own.
                if (studio.playsTrack())
                    studio.setPlaysTrack (false);
                studio.pressPad (part, loop);
            };
            addAndMakeVisible (pad);
        }
    }

    const Knob metal { juce::Colour (0xff1a1b1d), juce::Colour (0xff8d9297), juce::Colour (0xff101112), juce::Colour (0xffa9aeb3), true };
    const auto add = [&] (const parts::Knob& k) { addAndMakeVisible (master.add (new Control (studio, k, metal, silk))); };
    add ({ "Master", "The volume of everything", [] (Settings& v) -> float& { return v.volume; } });
    add ({ "Pump", "Ducks everything else at each kick, which makes it breathe", [] (Settings& v) -> float& { return v.pump; } });
    add ({ "Swing", "Straight to the left, more shuffle to the right", [] (Settings& v) -> float& { return v.swing; } });
}

void Mixer::refresh (bool blink)
{
    for (auto* k : master)
        k->refresh();
    for (std::size_t i = 0; i < strips.size(); ++i)
    {
        auto& strip = strips[i];
        strip.fader->refresh();
        for (auto* k : strip.knobs)
            k->refresh();
        for (auto* pad : strip.pads)
            pad->refresh (blink);
        strip.meter.push (studio.engine.takePeak (static_cast<house::Part> (i)));
    }
}

juce::Rectangle<int> Mixer::stripArea (int i) const
{
    const auto all = getLocalBounds().withTrimmedLeft (12).withTrimmedRight (160);
    return { all.getX() + all.getWidth() * i / house::numParts, 10, all.getWidth() / house::numParts - 8, getHeight() - 26 };
}

void Mixer::paintBackdrop (juce::Graphics& g) const
{
    drawPlate (g, getLocalBounds().toFloat().withTrimmedBottom (8.0f), juce::Colour (0xff2d2f33), juce::Colour (0xff1d1f22), 7.0f);
    for (int i = 0; i < house::numParts; ++i)
    {
        const auto r = stripArea (i);
        const auto& part = parts::of (static_cast<house::Part> (i));
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 5.0f, 1.0f);
        g.setColour (part.light);
        g.fillRoundedRectangle (r.toFloat().withHeight (3.0f), 1.5f);
        g.setFont (wide (14.0f));
        g.drawText (juce::String (part.name).toUpperCase(), r.withHeight (40).withTrimmedLeft (14), juce::Justification::centredLeft, false);

        // The slot of the fader, with its scale
        const auto fader = strips[static_cast<std::size_t> (i)].fader->getBounds().toFloat();
        const auto slot = juce::Rectangle<float> (7.0f, fader.getHeight() - 18.0f).withCentre (fader.getCentre());
        for (int m = 0; m <= 10; ++m)
        {
            const auto y = slot.getY() + 7.0f + (slot.getHeight() - 14.0f) * static_cast<float> (m) / 10.0f;
            const auto w = m % 5 == 0 ? 17.0f : 11.0f;
            g.setColour (silk.withAlpha (m % 5 == 0 ? 0.75f : 0.35f));
            for (const auto side : { -1.0f, 1.0f })
                g.drawLine (slot.getCentreX() + side * 8.0f, y, slot.getCentreX() + side * (8.0f + w), y, 1.2f);
        }
        drawRecess (g, slot, 3.5f, juce::Colour (0xff050506));
    }
    const auto right = getLocalBounds().removeFromRight (154).withTrimmedTop (10).withHeight (getHeight() - 26).withTrimmedRight (12);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.fillRoundedRectangle (right.toFloat(), 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (right.toFloat().reduced (0.5f), 5.0f, 1.0f);
}

void Mixer::resized()
{
    backdrop.setBounds (getLocalBounds());
    for (int i = 0; i < house::numParts; ++i)
    {
        auto& strip = strips[static_cast<std::size_t> (i)];
        const auto r = stripArea (i).reduced (10, 0);
        for (int k = 0; k < strip.knobs.size(); ++k)
            strip.knobs[k]->setBounds (r.getX() + 4, r.getY() + 42 + k * 72, 78, 70);
        strip.meter.setBounds (r.getRight() - 16, r.getY() + 48, 14, faderHeight + 24);
        strip.fader->setBounds (r.getX() + 104, r.getY() + 38, 64, faderHeight + 44);
        const auto pads = r.withTop (r.getY() + 336).withTrimmedBottom (2).expanded (4, 0);
        for (int p = 0; p < strip.pads.size(); ++p)
            strip.pads[p]->setBounds (pads.getX() + (p % 2) * pads.getWidth() / 2, pads.getY() + (p / 2) * pads.getHeight() / 2, pads.getWidth() / 2, pads.getHeight() / 2);
    }

    auto right = getLocalBounds().removeFromRight (154).withTrimmedRight (12).withTrimmedTop (22).withTrimmedBottom (26);
    const auto each = right.getHeight() / master.size();
    for (auto* k : master)
        k->setBounds (right.removeFromTop (each).withSizeKeepingCentre (112, 128));
}
