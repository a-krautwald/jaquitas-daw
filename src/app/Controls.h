#pragma once

#include "Look.h"
#include "Studio.h"

/** A knob or fader for one value of the project. Turning it is one step to undo. */
class Control final : public juce::Slider
{
public:
    using Value = std::function<float& (house::Settings&)>;

    enum class Kind { knob, fader };
    Control (Studio&, Kind, const juce::String& name, const juce::String& help, juce::Colour light, juce::Colour lettering, Value);

    /** Shows what the project says. */
    void refresh();

private:
    Studio& studio;
    Value value;
};

/** One of the four pads of a channel. Blinks while it waits for the next bar. */
class Pad final : public juce::Button
{
public:
    Pad (const juce::String& name, juce::Colour);
    enum class State { off, waiting, on };
    void setState (State, bool blink);
    State state() const { return shown; }
    /** Compares what's chosen with what's playing in this bar. */
    static State stateOf (Studio&, house::Part, int loop);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour colour;
    State shown = State::off;
    bool isBright = false;
};

/** Turn it to move through the track. The ring of lights runs round once a bar. */
class JogWheel final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit JogWheel (Studio& s) : studio (s) { setTooltip ("Turn it to move through the track"); }
    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    float angleOf (const juce::MouseEvent&) const;

    Studio& studio;
    int step = -1, bar = 0, target = 0;
    float turned = 0.0f, lastAngle = 0.0f, rest = 0.0f;
};

/** A big round one, for Cue and Play. */
class RoundButton final : public juce::Button
{
public:
    RoundButton (const juce::String& name, juce::Colour c) : Button (name), colour (c) { setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::Colour colour;
};

/** Rows of 16 lit buttons to click or paint on. */
class StepGrid final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    explicit StepGrid (juce::Colour c) : colour (c) {}

    int numRows = 0, gap = 4;
    /** 0 is off, 1 on, and 2 accented. */
    std::function<int (int row, int step)> get;
    std::function<void()> begin;
    std::function<void (int row, int step, int value)> set;

    void setStep (int stepOrMinusOne);
    juce::Rectangle<int> cell (int row, int step) const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    void paintAt (juce::Point<int>);

    juce::Colour colour;
    int now = -1, painting = 0, lastRow = -1, lastStep = -1;
};

/** Buttons of which one is on. */
class Switch final : public juce::Component
{
public:
    Switch (const juce::StringArray& names, juce::Colour);
    void choose (int);
    void resized() override;
    std::function<void (int)> onChoose;
    juce::OwnedArray<juce::TextButton> buttons;
};

/** Bars of light for how loud a channel is. */
class Meter final : public juce::Component
{
public:
    void push (float peak);
    void paint (juce::Graphics&) override;

private:
    float level = 0.0f;
};
