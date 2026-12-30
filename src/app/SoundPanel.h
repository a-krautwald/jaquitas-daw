#pragma once

#include "Controls.h"

/** The second page of a synth: its waves, filter, envelope and effects, in the order that the sound goes through them. */
class SoundPanel final : public juce::Component
{
public:
    SoundPanel (Studio&, house::Part, const parts::Machine&);
    void refresh();
    void resized() override;

    std::unique_ptr<Switch> waves, octaves;
    enum Section { wave, filter, envelope, effects, numSections };
    std::array<juce::OwnedArray<Control>, numSections> controls;

private:
    /** A glass display with one line of light. */
    class Trace final : public juce::Component
    {
    public:
        explicit Trace (juce::Colour c) : colour (c) { setInterceptsMouseClicks (false, false); }
        /** From bottom to top is 0 to 1. */
        void show (std::vector<float>);
        void paint (juce::Graphics&) override;

    private:
        const juce::Colour colour;
        std::vector<float> line;
    };

    void hear();
    void paintBackdrop (juce::Graphics&) const;
    juce::Rectangle<int> area (int section) const;

    Studio& studio;
    const house::Part part;
    const parts::Machine& machine;
    look::Backdrop backdrop;
    Trace shape, loudness;
    house::BassSound shownBass;
    house::LeadSound shownLead;
    float shownTempo = 0.0f; // nothing yet
};
