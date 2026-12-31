#pragma once

#include "Controls.h"
#include "engine/Beats.h"

/** Cuts a loop out of a song: it finds the beats, and you pick the ones you want. Or a piece of any sound, without beats.
    Opens on top of the sampler. */
class ClipEditor final : public juce::Component
{
public:
    /** What was picked, to come back to later. */
    struct Choice
    {
        bool isLoop = true;
        house::Beats beats;
        std::size_t first = 0, count = 0; // in beats
        double from = 0.0, to = 0.0;      // in samples, for a sound without beats
    };

    /** Reads the song in the background. With a choice, it starts from that instead of looking for the beats again. */
    ClipEditor (Studio&, const juce::File&, std::optional<Choice> = {});
    ~ClipEditor() override;

    void refresh();
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isReady() const { return song != nullptr; }

    std::function<void (house::SamplePtr)> onUse;
    std::function<void()> onCancel;
    std::function<void (const juce::String&)> onProblem;

    //==============================================================================
    const Choice& choice() const { return picked; }
    house::SamplePtr cut() const;
    /** From a beat, as many as there are up to four bars. */
    void pick (std::size_t first, std::size_t count);
    void pickSound (double from, double to);
    void setLoops (bool);
    /** To the bar that's nearest to this place in the song. */
    void jumpTo (double sample);
    void listen (bool);
    void use();

    const juce::File file;
    /** The whole song, and the part that's being cut. */
    class Wave final : public juce::Component,
                       public juce::SettableTooltipClient
    {
    public:
        Wave (ClipEditor& e, bool whole) : editor (e), isWhole (whole) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        float xOf (double sample) const;
        double sampleAt (float x) const;

    private:
        enum class Drag { nothing, song, both, start, end };
        Drag handleAt (float x) const;
        void drag (float x);
        double start() const;
        double length() const;

        ClipEditor& editor;
        const bool isWhole;
        Drag dragging = Drag::nothing;
        double anchor = 0.0;
    };
    Wave whole { *this, true }, close { *this, false };
    Switch kinds, bars;
    juce::TextButton earlier { "<" }, later { ">" }, halve { "Half as many" }, divide { "Twice as many" }, offbeat { "Half a beat over" }, nudgeBack { "<" }, nudgeOn { ">" };
    juce::TextButton listenButton { "Listen" }, cancel { "Cancel" }, useButton { "Use this loop" };

private:
    /** How loud the lows, the middle and the highs are, for a picture like the ones on a DJ player. */
    struct Picture
    {
        static constexpr std::size_t samplesPerDot = 128;
        std::vector<std::array<float, 3>> dots;
    };
    class Loader;

    void started();
    void changeBeats (const std::function<void (house::Beats&)>&);
    void changed (bool isDone = true);
    void show (double from, double to);
    /** The beat that a place in the song belongs to. */
    std::size_t beatAt (double sample) const;
    double songLength() const { return static_cast<double> (song->left.size()); }
    double pickedFrom() const { return picked.isLoop ? picked.beats.at[picked.first] : picked.from; }
    double pickedTo() const { return picked.isLoop ? picked.beats.at[picked.first + picked.count] : picked.to; }
    juce::String summary() const;
    juce::Rectangle<int> titleArea() const;
    void paintBackdrop (juce::Graphics&) const;

    Studio& studio;
    look::Backdrop backdrop;
    std::unique_ptr<Loader> loader;
    house::SamplePtr song;
    Picture picture;
    Choice picked;
    double viewStart = 0.0, viewLength = 1.0;
    bool isListening = false, hasPaintedLoops = true, isUsed = false;
    float progress = 0.0f, place = -1.0f, tempo = 0.0f;
};
