#pragma once

#include "SoundPanel.h"

/** The machine behind one channel, where its loops and its sound are made. One is open at a time. */
class MachineView final : public juce::Component,
                          public juce::FileDragAndDropTarget
{
public:
    MachineView (Studio&, house::Part);
    void refresh();
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    const house::Part part;
    /** The row of a drum, or nothing for the sampler. */
    std::function<void (std::optional<house::Drum>)> onLoadSample;
    std::function<void (std::optional<house::Drum>, const juce::File&)> onDrop;

    /** Whether what's in the sampler can be cut again, and how. */
    std::function<bool()> canTrim;
    std::function<void()> onTrim;

    StepGrid grid;
    Switch loops;
    juce::TextButton surprise { "Surprise me" }, clear { "Clear" }, load { "Load a sound" }, original { "Built-in" }, trim { "Trim" };
    juce::OwnedArray<juce::TextButton> names, loads;
    std::unique_ptr<Switch> kinds, modes, pages;
    std::unique_ptr<SoundPanel> panel; // the second page of a synth
    /** The steps, or the sound. */
    void showPanel (bool);

private:
    int loop() const { return studio.settings().loop[static_cast<std::size_t> (part)]; }
    void setUpDrums();
    void setUpNotes();
    void change (const std::function<void (house::Settings&)>&);
    void showSamples();
    void paintBackdrop (juce::Graphics&) const;
    const parts::Machine& machine() const { return parts::machineOf (part, studio.settings().kit); }
    void dress();

    /** The sampler's display. */
    class Wave final : public juce::Component
    {
    public:
        explicit Wave (Studio& s) : studio (s) { setInterceptsMouseClicks (false, false); }
        void refresh();
        void paint (juce::Graphics&) override;

    private:
        Studio& studio;
        house::SamplePtr sample;
        house::SamplerSound sound;
        std::vector<float> peaks;
    };

    Studio& studio;
    look::Backdrop backdrop;
    juce::OwnedArray<Control> knobs, rowKnobs;
    std::unique_ptr<Wave> display;
    int dressedAs = -1; // the kit
};
