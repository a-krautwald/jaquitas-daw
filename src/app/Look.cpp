#include "Look.h"

#include <BinaryData.h>

namespace look
{
namespace
{
struct Lettering
{
    juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor (BinaryData::BarlowCondensedSemiBold_ttf, static_cast<std::size_t> (BinaryData::BarlowCondensedSemiBold_ttfSize));
};
} // namespace

juce::Font font (float height)
{
    const juce::SharedResourcePointer<Lettering> lettering;
    return juce::Font (juce::FontOptions (lettering->typeface).withHeight (height));
}

void drawScrew (juce::Graphics& g, juce::Point<float> centre)
{
    const auto r = juce::Rectangle<float> (10.0f, 10.0f).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillEllipse (r);
    g.setColour (juce::Colour (0xff55585b));
    g.fillEllipse (r.reduced (1.5f));
    g.setColour (juce::Colour (0xff222426));
    g.drawLine (centre.x - 2.6f, centre.y - 1.4f, centre.x + 2.6f, centre.y + 1.4f, 1.3f);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom, float corner)
{
    g.setColour (shadow);
    g.fillRoundedRectangle (r.reduced (2.0f, 0.0f).translated (0.0f, 6.0f), corner);
    g.setGradientFill (juce::ColourGradient::vertical (top, bottom, r));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawLine (r.getX() + corner, r.getY() + 1.0f, r.getRight() - corner, r.getY() + 1.0f, 1.5f);
}

void drawLcd (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (juce::Colour (0xff10160d));
    g.fillRoundedRectangle (r, 4.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff151c11), juce::Colour (0xff222d1c), r));
    g.fillRoundedRectangle (r.reduced (1.5f), 3.0f);
}

void drawLed (juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, bool on)
{
    const auto r = juce::Rectangle<float> (2.0f * radius, 2.0f * radius).withCentre (centre);
    if (on)
    {
        g.setGradientFill ({ colour.withAlpha (0.55f), centre, colour.withAlpha (0.0f), centre.translated (2.4f * radius, 0.0f), true });
        g.fillEllipse (r.expanded (1.4f * radius));
    }
    g.setColour (on ? colour.brighter (0.4f) : colour.withMultipliedBrightness (0.22f));
    g.fillEllipse (r);
}

//==============================================================================
Theme::Theme()
{
    setColour (juce::ResizableWindow::backgroundColourId, table);
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff43474a));
    setColour (juce::TextButton::buttonOnColourId, amber);
    setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff2a2d2f));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amber);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::TooltipWindow::backgroundColourId, paper);
    setColour (juce::TooltipWindow::textColourId, ink);
}

void Theme::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position, float start, float end, juce::Slider& s)
{
    const auto hasName = s.getName().isNotEmpty();
    auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    if (hasName)
    {
        g.setColour (s.findColour (juce::Slider::textBoxTextColourId));
        g.setFont (font (area.getWidth() > 90.0f ? 19.0f : 16.0f));
        g.drawText (s.getName(), area.removeFromBottom (18.0f), juce::Justification::centred, false);
    }
    const auto size = juce::jmin (area.getWidth(), area.getHeight()) - 2.0f;
    const auto dial = area.withSizeKeepingCentre (size, size);
    const auto centre = dial.getCentre();
    const auto thickness = juce::jmax (3.0f, size * 0.09f), radius = 0.5f * (size - thickness), angle = start + position * (end - start);

    juce::Path groove, light;
    groove.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, end, true);
    light.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, start, angle, true);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (groove, juce::PathStrokeType (thickness));
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (light, juce::PathStrokeType (thickness));

    const auto cap = dial.reduced (thickness * 1.35f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (cap.translated (0.0f, 2.5f));
    g.setGradientFill ({ juce::Colour (0xff64686c), centre.x, cap.getY(), juce::Colour (0xff1e2022), centre.x, cap.getBottom(), false });
    g.fillEllipse (cap);
    juce::Path pointer;
    const auto length = cap.getWidth() * 0.27f, wide = juce::jmax (2.5f, cap.getWidth() * 0.075f);
    pointer.addRoundedRectangle (-0.5f * wide, -0.5f * cap.getHeight() + 2.0f, wide, length, 1.0f);
    g.setColour (juce::Colours::white);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
    if (s.hasKeyboardFocus (false))
    {
        g.setColour (juce::Colours::white);
        g.drawEllipse (dial, 1.5f);
    }
}

void Theme::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float position, float, float, juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centre = area.getCentreX();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (juce::Rectangle<float> (7.0f, area.getHeight() + 16.0f).withCentre (area.getCentre()), 3.5f);
    const auto cap = juce::Rectangle<float> (38.0f, 24.0f).withCentre ({ centre, position });
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (0.0f, 3.0f), 3.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xffe4e6e8), juce::Colour (0xff999da0), cap));
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId).darker (0.2f));
    g.fillRect (cap.withSizeKeepingCentre (38.0f, 3.0f));
    if (s.hasKeyboardFocus (false))
    {
        g.setColour (juce::Colours::white);
        g.drawRoundedRectangle (cap.expanded (2.0f), 4.0f, 1.5f);
    }
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool highlighted, bool down)
{
    const auto lit = b.getToggleState();
    auto r = b.getLocalBounds().toFloat().withTrimmedBottom (3.0f);
    const auto pressed = down || lit;
    if (! b.isEnabled())
        g.setOpacity (0.4f);
    g.setColour (juce::Colour (0xff141617).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 5.0f);
    if (pressed)
        r.translate (0.0f, 1.5f);
    const auto c = (highlighted ? colour.brighter (0.15f) : colour).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f);
    g.setGradientFill (juce::ColourGradient::vertical (c.brighter (0.15f), c.darker (0.25f), r));
    g.fillRoundedRectangle (r, 5.0f);
    if (b.hasKeyboardFocus (false))
    {
        g.setColour (juce::Colours::white);
        g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 1.5f);
    }
}

void Theme::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedBottom (2).reduced (3, 0), juce::Justification::centred, 1, 0.8f);
}

juce::Font Theme::getPopupMenuFont() { return font (19.0f); }
juce::Font Theme::getTextButtonFont (juce::TextButton&, int height) { return font (juce::jlimit (14.0f, 19.0f, static_cast<float> (height) * 0.5f)); }
} // namespace look
