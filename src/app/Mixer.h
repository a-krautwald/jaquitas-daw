#pragma once

#include "Controls.h"

/** A channel for each part, laid out like the mixer of a DJ controller, with its pads underneath. */
class Mixer final : public juce::Component
{
public:
    explicit Mixer (Studio&);
    void refresh (bool blink);
    void resized() override;

    struct Strip
    {
        std::unique_ptr<Control> fader;
        juce::OwnedArray<Control> knobs;
        juce::OwnedArray<Pad> pads;
        Meter meter;
    };
    std::array<Strip, house::numParts> strips;

private:
    static constexpr int faderHeight = 244;
    juce::Rectangle<int> stripArea (int) const;
    void paintBackdrop (juce::Graphics&) const;

    Studio& studio;
    look::Backdrop backdrop;
    juce::OwnedArray<Control> master;
};
