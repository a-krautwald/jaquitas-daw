#pragma once

#include "Controls.h"

/** The whole track on the display: a lane for each part, in blocks of four bars, drawn like the waveforms in DJ software. */
class SongView final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit SongView (Studio&);
    /** Follows the track. */
    void refresh();
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

    juce::Rectangle<int> block (int part, int index) const;
    int needleX() const { return needle.getBounds().getCentreX(); }

private:
    static constexpr int numBlocks = house::numBars / Studio::barsInBlock, names = 84, header = 26;
    using Pictures = std::array<std::array<parts::Picture, house::numLoops>, house::numParts>;

    /** Its own component, so that nothing else is painted when it moves. */
    class Needle final : public juce::Component
    {
    public:
        Needle() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        bool isRecording = false;
    };

    float xOf (float bar) const;
    void paintAt (juce::Point<int>);
    void paintLanes (juce::Graphics&) const;

    Studio& studio;
    house::Song song = house::Settings::silence();
    Pictures pictures {};
    look::Backdrop lanes;
    Needle needle;
    int lane = -1, last = -1, painting = -1;
};
