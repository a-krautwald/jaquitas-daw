#pragma once

#include "Controller.h"
#include "MachineView.h"
#include "PathView.h"
#include "SongView.h"
#include "Updater.h"

/** The whole window, always 1280 by 720. ScaledView makes it fit. */
class MainComponent final : public juce::Component,
                            private juce::Timer,
                            private juce::ChangeListener
{
public:
    explicit MainComponent (Studio&);
    ~MainComponent() override;

    static constexpr int width = 1280, height = 720;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Brings everything up to date. Happens by itself thirty times a second. */
    void refresh();
    void say (const juce::String&, bool isProblem = false, const juce::File& toShow = {});

    void openMachine (std::optional<house::Part>);
    void openPath();
    void exportWav (int barsOrWholeTrack);
    void loadSample (std::optional<house::Drum>, const juce::File&);

    std::function<void()> onSoundSettings;
    /** Starts the new version once this one has closed. */
    std::function<void (const juce::File&)> onRestart;

    Studio& studio;
    Updater updater;
    Controller controller;
    SongView song;
    PathView path;
    std::unique_ptr<MachineView> machine;
    juce::TextButton newTrack { "New" }, open { "Open" }, save { "Save" }, record { "Record" }, slower { "-" }, faster { "+" }, undo { "Undo" }, redo { "Redo" },
        exportButton { "Save as a WAV" }, sound { "Sound" }, showFile { "Show it" }, update;
    Switch modes;

private:
    void timerCallback() override { refresh(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void chooseNew();
    void startNew (int index);
    void chooseOpen();
    void chooseSave (std::function<void()> afterwards = {});
    void chooseExport();
    void chooseSample (std::optional<house::Drum>);
    /** Asks first if there's something that isn't saved. */
    void afterSaving (std::function<void()>);
    void changeTempo (int by);
    void showUpdates();
    juce::Rectangle<int> surface() const;

    look::Theme theme;
    juce::TooltipWindow tooltips { this, 900 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    juce::File messageFile;
    bool messageIsProblem = false;
    juce::uint32 messageUntil = 0;
    int ticks = 0;
};

/** Fits the window into whatever space there is. */
class ScaledView final : public juce::Component
{
public:
    explicit ScaledView (std::unique_ptr<MainComponent> c) : content (std::move (c))
    {
        addAndMakeVisible (*content);
        setSize (MainComponent::width, MainComponent::height);
    }

    void paint (juce::Graphics& g) override { g.fillAll (look::table); }

    void resized() override
    {
        const auto scale = juce::jmin (static_cast<float> (getWidth()) / MainComponent::width, static_cast<float> (getHeight()) / MainComponent::height);
        content->setTransform (juce::AffineTransform::scale (scale).translated (0.5f * (static_cast<float> (getWidth()) - scale * MainComponent::width),
                                                                                0.5f * (static_cast<float> (getHeight()) - scale * MainComponent::height)));
    }

private:
    std::unique_ptr<MainComponent> content;
};
