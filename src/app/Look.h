#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Metal, plastic, rubber, glass and lamps. All of it is drawn in code, except for the lettering. */
namespace look
{
const juce::Colour chassis { 0xff1c1d20 }, ink { 0xff1a1a1b }, silk { 0xffd9dcdf }, faint { 0xff8b9095 };
const juce::Colour go { 0xff3fe06a }, amber { 0xffffa62b }, hot { 0xffff4326 }, ice { 0xff9cc8ff };

/** For labels. */
juce::Font font (float height);
/** For what's written on the front of a machine. */
juce::Font wide (float height);
/** Seven bars of light to a digit. */
juce::Font digits (float height);

//==============================================================================
/** A sheet of painted metal or plastic: a slight sheen, some grain and a lit edge. */
void drawPlate (juce::Graphics&, juce::Rectangle<float>, juce::Colour top, juce::Colour bottom, float corner, float grain = 1.0f);
/** Something set into the plate. */
void drawRecess (juce::Graphics&, juce::Rectangle<float>, float corner, juce::Colour = juce::Colour (0xff0c0d0e));
/** A black glass display. */
void drawGlass (juce::Graphics&, juce::Rectangle<float>, float corner);
void drawReflection (juce::Graphics&, juce::Rectangle<float>, float corner);
void drawBolt (juce::Graphics&, juce::Point<float> centre, float radius = 6.0f);
void drawWood (juce::Graphics&, juce::Rectangle<float>);
void drawLed (juce::Graphics&, juce::Point<float> centre, float radius, juce::Colour, bool on);
/** Light that falls around a lamp. */
void drawGlow (juce::Graphics&, juce::Rectangle<float>, float corner, juce::Colour, float spread);
/** Lit digits over the ones that aren't. */
void drawDigits (juce::Graphics&, const juce::String&, int places, juce::Rectangle<float>, float height, juce::Colour, juce::Justification = juce::Justification::centred);

struct Knob
{
    juce::Colour skirt { 0xff17181a }, cap { 0xff2b2d30 }, line { 0xffffffff }, marks { 0xffa9aeb3 };
    bool isMetal = false;
};
/** angle is 0 at the top. */
void drawKnob (juce::Graphics&, juce::Rectangle<float>, const Knob&, float start, float end, float angle, bool highlighted);
void drawFaderCap (juce::Graphics&, juce::Rectangle<float>, juce::Colour line, bool highlighted);

//==============================================================================
/** For the buttons, menus and hints. A button's buttonOnColourId is its lamp. */
class Theme final : public juce::LookAndFeel_V4
{
public:
    Theme();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getPopupMenuFont() override;
    int getSliderThumbRadius (juce::Slider&) override { return 16; } // half a cap, so all of it fits at the ends
    juce::Font getSliderPopupFont (juce::Slider&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
};

/** The part of a view that never moves. It's painted once and kept as a picture, so what does move is cheap to draw on top. */
class Backdrop final : public juce::Component
{
public:
    explicit Backdrop (std::function<void (juce::Graphics&)> p) : painter (std::move (p))
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
    }
    void paint (juce::Graphics& g) override { painter (g); }

private:
    std::function<void (juce::Graphics&)> painter;
};
} // namespace look
