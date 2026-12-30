#pragma once

#include "Controls.h"

/** Makes a track one step at a time: pick a loop for each part, then a shape, then the levels. Covers the whole window. */
class PathView final : public juce::Component
{
public:
    explicit PathView (Studio&);

    /** Starts at the first step, with only the drums. Each of the next steps brings in its own part. */
    void restart();
    void refresh (bool blink);
    void say (const juce::String&);
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onClose, onExport;
    /** To the machine behind this step. */
    std::function<void (house::Part)> onOpenMachine;

    static constexpr int numPages = 6;
    void show (int page);
    juce::OwnedArray<juce::TextButton> steps, shapes;
    juce::OwnedArray<Pad> pads;
    juce::TextButton back { "Back" }, next, surprise { "Surprise me" }, machine { "Open the machine" }, close { "Close" }, play { "Play" }, save { "Save as a WAV" };

    Switch kits;

private:
    bool isPart() const { return page < house::numParts; }
    juce::Rectangle<int> panel() const;

    Studio& studio;
    int page = 0, furthest = 0;
    juce::String message;
    juce::OwnedArray<Control> knobs; // those of this step
};
