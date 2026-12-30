#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** How everything looks. All of it is drawn in code, except for the font. */
namespace look
{
const juce::Colour table { 0xff0e5a5c }, shadow { 0xff0a4042 }, paper { 0xfff6efe0 }, ink { 0xff1b1b1b };
const juce::Colour master { 0xff8fb8ff }, go { 0xff4fdc5b }, amber { 0xffffb347 }, lcd { 0xffb9ec6a };

juce::Font font (float height);
void drawScrew (juce::Graphics&, juce::Point<float> centre);
/** The front of a box, or of the controller. */
void drawPanel (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, float corner);
void drawLcd (juce::Graphics&, juce::Rectangle<float>);
void drawLed (juce::Graphics&, juce::Point<float> centre, float radius, juce::Colour, bool on);

/** For knobs, faders and keys. A slider's rotarySliderFillColourId is its light, and textBoxTextColourId its lettering. */
class Theme final : public juce::LookAndFeel_V4
{
public:
    Theme();
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float position, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float position, float low, float high, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 12; }
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
};
} // namespace look
