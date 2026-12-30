#pragma once

#include "Parts.h"
#include "Studio.h"

/** The whole track on the controller's screen: a lane for each part, in blocks of four bars. */
class SongView final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit SongView (Studio&);
    /** Follows the track. */
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    juce::Rectangle<int> block (int part, int index) const;

private:
    static constexpr int numBlocks = house::numBars / Studio::barsInBlock, names = 76, header = 26;
    float xOf (int bar) const;
    void paintAt (juce::Point<int>);

    Studio& studio;
    int bar = 0, lane = -1, last = -1, painting = -1;
};
