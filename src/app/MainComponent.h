#pragma once

#include "ClipEditor.h"
#include "Deck.h"
#include "MachineView.h"
#include "Mixer.h"
#include "SongView.h"
#include "Updater.h"

/** A small display, painted only when it says something else. */
class ProjectDisplay final : public juce::Button
{
public:
    ProjectDisplay() : Button ("Projects") { setMouseClickGrabsKeyboardFocus (false); }
    void show (const juce::String&, bool isUnsaved, bool isMessage, bool isProblem);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    juce::String text;

private:
    bool unsaved = false, message = false, problem = false;
};

class TempoDisplay final : public juce::Component
{
public:
    void show (int bpm);
    void paint (juce::Graphics&) override;

private:
    int tempo = 0;
};

/** The whole window, always 1360 by 800. ScaledView makes it fit. */
class MainComponent final : public juce::Component
{
public:
    explicit MainComponent (Studio&);
    ~MainComponent() override;

    static constexpr int width = 1360, height = 800;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    /** Brings everything up to date. Happens by itself at every new picture of the screen, and paints only what's different. */
    void refresh();
    void say (const juce::String&, bool isProblem = false, const juce::File& toShow = {});

    void openMachine (std::optional<house::Part>);
    void togglePlay();
    void exportWav (int barsOrWholeTrack);
    /** A sound for a drum is used as it is. One for the sampler opens the clip editor. */
    void loadSample (std::optional<house::Drum>, const juce::File&);
    void openCutter (const juce::File&, std::optional<ClipEditor::Choice> = {});
    void closeCutter();

    std::function<void()> onSoundSettings;
    /** Starts the new version once this one has closed. */
    std::function<void (const juce::File&)> onRestart;

    Studio& studio;
    Updater updater;
    Deck deck;
    Mixer mixer;
    SongView song;
    std::unique_ptr<MachineView> machine;
    std::unique_ptr<ClipEditor> cutter;
    ProjectDisplay projects;
    TempoDisplay tempo;
    /** The mixer, then the machines. */
    Switch views;
    juce::TextButton open { "Open" }, save { "Save" }, slower { "-" }, faster { "+" }, undo { "Undo" }, redo { "Redo" }, exportButton { "Save WAV" }, sound { "Sound" }, showFile { "Show it" }, update;

private:
    void chooseProject();
    void started();
    void chooseOpen();
    void chooseSave (std::function<void()> afterwards = {});
    void chooseExport();
    void chooseSample (std::optional<house::Drum>);
    /** Asks first if there's something that isn't saved. */
    void afterSaving (std::function<void()>);
    void changeTempo (int by);
    void showUpdates();
    void toggleRecord();
    void paintBackdrop (juce::Graphics&) const;
    juce::Rectangle<int> surface() const;

    /** What the sampler has now, and where it was cut from, for as long as the app is open. */
    struct LastCut
    {
        std::weak_ptr<const house::Sample> clip;
        juce::File file;
        ClipEditor::Choice choice;
    };
    std::optional<LastCut> lastCut;
    bool canTrim() const { return lastCut && ! lastCut->clip.expired() && lastCut->clip.lock() == studio.project().samplerSound; }

    look::Theme theme;
    juce::TooltipWindow tooltips { this, 900 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    juce::File messageFile;
    bool messageIsProblem = false;
    juce::uint32 messageUntil = 0;
    juce::uint32 lastProgress = 0;
    look::Backdrop backdrop;
    juce::VBlankAttachment screen { this, [this] { refresh(); } };
};

/** Fits the window into whatever space there is. */
class ScaledView final : public juce::Component
{
public:
    explicit ScaledView (std::unique_ptr<MainComponent> c) : content (std::move (c))
    {
        addAndMakeVisible (*content);
        setOpaque (true); // a window that isn't is painted as a whole every time on Windows
        setSize (MainComponent::width, MainComponent::height);
    }

    void paint (juce::Graphics& g) override { g.fillAll (look::chassis); }

    void resized() override
    {
        const auto scale = juce::jmin (static_cast<float> (getWidth()) / MainComponent::width, static_cast<float> (getHeight()) / MainComponent::height);
        content->setTransform (juce::AffineTransform::scale (scale).translated (0.5f * (static_cast<float> (getWidth()) - scale * MainComponent::width),
                                                                                0.5f * (static_cast<float> (getHeight()) - scale * MainComponent::height)));
    }

private:
    std::unique_ptr<MainComponent> content;
};
