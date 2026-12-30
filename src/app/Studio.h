#pragma once

#include "engine/Engine.h"

#include <juce_events/juce_events.h>

#include <optional>

/** Everything a person can do to a project, for any kind of interface to sit on top of: changing, playing, undoing, saving and exporting.
    Use it from the message thread. It tells its listeners when something has changed. */
class Studio final : public juce::ChangeBroadcaster,
                     private juce::MultiTimer
{
public:
    struct Folders
    {
        juce::File projects, exports, lastSession;
        static Folders usual();
    };

    /** Carries on where the last session ended, if there was one. */
    explicit Studio (Folders);
    ~Studio() override;

    house::Engine engine;
    const Folders folders;

    //==============================================================================
    const house::Project& project() const   { return current; }
    const house::Settings& settings() const { return current.settings; }

    /** Call before a change, or before a row of changes that belong together, such as while a knob is being turned.
        A whole recording is one step to undo, so this does nothing during one. */
    void beginChange();
    void change (const std::function<void (house::Settings&)>&);

    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const { return ! undone.empty() && ! recording; }

    /** Pressing the loop that's on turns the part off, like a pad on a DJ controller. */
    void pressPad (house::Part, int loop);

    /** Fills four bars of the track with a loop, or empties them with -1. */
    static constexpr int barsInBlock = 4;
    void setBlock (house::Part, int block, int loop);

    /** One of the user's own sounds: in place of a drum, or in the sampler. */
    juce::Result loadSample (house::Drum, const juce::File&);
    juce::Result loadSamplerSound (const juce::File&);
    /** These go back to the built-in sound. */
    void removeSample (house::Drum);
    void removeSamplerSound();

    //==============================================================================
    void togglePlay();
    /** Back to the start of the track. */
    void cue();
    /** Whether Play goes through the track, or repeats the chosen loops. */
    void setPlaysTrack (bool);
    bool playsTrack() const { return tracks; }

    /** Writes what's played with the pads into the track, from the bar that it's at. */
    void toggleRecord();
    bool isRecording() const { return recording; }
    /** Notes what's playing. Happens by itself many times a second. */
    void recordBar();

    //==============================================================================
    /** Starts from one of the templates. */
    void newProject (int index);
    juce::Result open (const juce::File&);
    juce::Result saveAs (const juce::File&);

    /** Where it was saved, or nothing yet. */
    const juce::File& file() const { return projectFile; }
    juce::String name() const      { return projectFile == juce::File() ? juce::String ("My track") : projectFile.getFileNameWithoutExtension(); }
    bool hasUnsavedChanges() const { return ! (current == saved); }

    struct Exported
    {
        juce::Result result;
        juce::File file;
    };
    /** Works on a copy in the background, so playing and changing can go on. Calls back on the message thread. */
    void exportWav (int barsOrWholeTrack, std::function<void (Exported)> done);
    /** From 0 to 1, or nothing when it isn't exporting. */
    std::optional<float> exportProgress() const;

    /** Remembers the project as it is, without touching the saved file. Happens by itself soon after every change. */
    void keepSession();

private:
    class Exporter;
    enum Timers { session, recorder };
    void timerCallback (int) override;
    void changed();
    void setSample (house::SamplePtr&, house::SamplePtr);
    void finishRecording();
    void restoreSession();

    house::Project current { house::makeTemplate (0) }, saved { current };
    std::vector<house::Project> done, undone;
    juce::File projectFile;
    std::unique_ptr<Exporter> exporter;
    bool recording = false, tracks = false;
    house::Engine::Bar recorded;
};
