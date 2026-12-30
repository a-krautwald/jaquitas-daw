#pragma once

#include "Parts.h"
#include "Studio.h"

/** A knob or fader for one value of the project. Turning it is one step to undo. */
class Control final : public juce::Slider
{
public:
    using Value = std::function<float& (house::Settings&)>;

    Control (Studio&, const parts::Knob&, const look::Knob&, juce::Colour lettering, bool hasName = true);
    /** A fader, with a line in this colour across its cap. */
    Control (Studio&, const juce::String& name, const parts::Knob&, juce::Colour line);

    /** Shows what the project says. */
    void refresh();
    void setLook (const look::Knob&, juce::Colour lettering);
    void paint (juce::Graphics&) override;
    void parentHierarchyChanged() override;

    /** Called when it's let go, to hear what it did. */
    std::function<void()> onTry;

private:
    void setUp (const juce::String& name, const parts::Knob&);

    Studio& studio;
    Value value;
    look::Knob style;
    juce::Colour colour; // of the lettering, or the line
    bool showsName = false;
};

/** One of the four rubber pads of a channel, lit from below, with a picture of its loop. Blinks while it waits for the next bar. */
class Pad final : public juce::Button
{
public:
    Pad (Studio&, house::Part, int loop);
    enum class State { off, waiting, on };
    void refresh (bool blink);
    State state() const { return shown; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    /** Compares what's chosen with what's playing in this bar. */
    State now() const;

    Studio& studio;
    const house::Part part;
    const int loop;
    State shown = State::off;
    parts::Picture picture {};
    bool isBright = false;
};

/** Turn it to move through the track. The display in the middle shows where it is. */
class JogWheel final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit JogWheel (Studio&);
    void refresh();
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    class Display final : public juce::Component
    {
    public:
        Display() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        int bar = 0, step = -1;
        float through = 0.0f; // the bar, from 0 to 1
    };
    float angleOf (const juce::MouseEvent&) const;

    Studio& studio;
    look::Backdrop wheel;
    Display display;
    double stepStarted = 0.0;
    int target = 0;
    float lastAngle = 0.0f, rest = 0.0f;
};

/** A big round one, for Cue and Play. */
class RoundButton final : public juce::Button
{
public:
    enum class Sign { cue, play };
    RoundButton (const juce::String& name, Sign s, juce::Colour c) : Button (name), sign (s), colour (c) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const Sign sign;
    juce::Colour colour;
};

/** Rows of 16 keys with a lamp in each, to click or paint on. A row of lights above them runs along with the music. */
class StepGrid final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    int numRows = 0, gap = 5;
    std::array<juce::Colour, 4> keys; // one for each beat
    juce::Colour lamp, lettering;

    /** 0 is off, 1 on, and 2 accented. */
    std::function<int (int row, int step)> get;
    std::function<void()> begin;
    std::function<void (int row, int step, int value)> set;

    static constexpr int lightsHeight = 24;
    /** Paints only what's different from last time. The step is -1 when this loop isn't heard. */
    void refresh (int stepOrMinusOne);
    juce::Rectangle<int> cell (int row, int step) const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    void paintAt (juce::Point<int>);
    void drawKey (juce::Graphics&, juce::Rectangle<float>, juce::Colour, int value, bool isNow) const;

    std::vector<int> shown;
    int now = -1, painting = -1, lastRow = -1, lastStep = -1;
};

/** Buttons of which one is on. */
class Switch final : public juce::Component
{
public:
    Switch (const juce::StringArray& names, juce::Colour, int perRow = 0);
    void choose (int);
    void resized() override;
    std::function<void (int)> onChoose;
    juce::OwnedArray<juce::TextButton> buttons;

private:
    const int perRow;
};

/** A column of lights for how loud a channel is. */
class Meter final : public juce::Component
{
public:
    void push (float peak);
    void paint (juce::Graphics&) override;

private:
    static constexpr int numLights = 15;
    float level = 0.0f;
    int lit = 0;
    double last = 0.0;
};
