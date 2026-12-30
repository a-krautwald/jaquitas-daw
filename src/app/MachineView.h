#pragma once

#include "Controls.h"

/** The box behind one channel, where its loops and its sound are made. One is open at a time. */
class MachineView final : public juce::Component,
                          public juce::FileDragAndDropTarget
{
public:
    MachineView (Studio&, house::Part);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    const house::Part part;
    std::function<void (house::Part)> onSwitch;
    std::function<void()> onClose;
    /** The row of a drum, or nothing for the sampler. */
    std::function<void (std::optional<house::Drum>)> onLoadSample;
    std::function<void (std::optional<house::Drum>, const juce::File&)> onDrop;

    StepGrid grid;
    Switch loops;
    juce::TextButton surprise { "Surprise me" }, clear { "Clear" }, close { "Close" }, load { "Load a sound" }, original { "Built-in sound" };
    juce::OwnedArray<juce::TextButton> tabs, names, loads;
    std::unique_ptr<Switch> kinds, modes;

private:
    int loop() const { return studio.settings().loop[static_cast<std::size_t> (part)]; }
    void setUpDrums();
    void setUpNotes();
    void change (const std::function<void (house::Settings&)>&);
    void showSamples();

    Studio& studio;
    juce::OwnedArray<Control> knobs, rowKnobs;
};
