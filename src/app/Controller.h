#pragma once

#include "Controls.h"

/** The playing surface: jog wheel, Cue and Play, and a channel for each part, laid out like a DJ controller. */
class Controller final : public juce::Component
{
public:
    explicit Controller (Studio&);
    void refresh (bool blink);
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void (house::Part)> onEdit;

    struct Strip
    {
        std::unique_ptr<Control> fader;
        juce::OwnedArray<Control> knobs;
        juce::OwnedArray<Pad> pads;
        juce::TextButton edit { "Edit" };
        Meter meter;
    };
    std::array<Strip, house::numParts> strips;
    JogWheel jog;
    RoundButton cue, play;

private:
    juce::Rectangle<int> stripArea (int) const;

    Studio& studio;
    juce::OwnedArray<Control> master;
};
