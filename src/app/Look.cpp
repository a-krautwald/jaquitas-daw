#include "Look.h"

#include <BinaryData.h>

namespace look
{
namespace
{
using Area = juce::Rectangle<float>;
const auto pi = juce::MathConstants<float>::pi;

struct Lettering
{
    static juce::Typeface::Ptr load (const char* data, int size) { return juce::Typeface::createSystemTypefaceFor (data, static_cast<std::size_t> (size)); }
    juce::Typeface::Ptr label = load (BinaryData::BarlowCondensedSemiBold_ttf, BinaryData::BarlowCondensedSemiBold_ttfSize),
                        wide = load (BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize),
                        digits = load (BinaryData::DSEG7ClassicBold_ttf, BinaryData::DSEG7ClassicBold_ttfSize);
};

juce::Font fontOf (juce::Typeface::Ptr Lettering::* face, float height)
{
    const juce::SharedResourcePointer<Lettering> lettering;
    return juce::Font (juce::FontOptions ((*lettering).*face).withHeight (height));
}

/** Specks for the paint, and streaks for brushed metal. */
struct Grain
{
    juce::Image specks { juce::Image::ARGB, 256, 256, true };
    Grain()
    {
        juce::Random random (909);
        const juce::Image::BitmapData pixels (specks, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x)
            {
                const auto v = random.nextFloat() - 0.5f;
                pixels.setPixelColour (x, y, (v > 0.0f ? juce::Colours::white : juce::Colours::black).withAlpha (std::abs (v) * 0.11f));
            }
    }
};

juce::ColourGradient down (juce::Colour top, juce::Colour bottom, Area r) { return juce::ColourGradient::vertical (top, bottom, r); }
} // namespace

juce::Font font (float height)   { return fontOf (&Lettering::label, height); }
juce::Font wide (float height)   { return fontOf (&Lettering::wide, height); }
juce::Font digits (float height) { return fontOf (&Lettering::digits, height); }

//==============================================================================
void drawPlate (juce::Graphics& g, Area r, juce::Colour top, juce::Colour bottom, float corner, float grain)
{
    juce::Path shape;
    shape.addRoundedRectangle (r, corner);
    juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 12, { 0, 4 }).drawForPath (g, shape);
    g.setGradientFill (down (top, bottom, r));
    g.fillPath (shape);

    const juce::SharedResourcePointer<Grain> noise;
    g.setFillType (juce::FillType (noise->specks, juce::AffineTransform::scale (0.5f)));
    g.setOpacity (grain);
    g.fillPath (shape);
    g.setOpacity (1.0f);

    // The light comes from above and to the left.
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.10f), r.getX(), r.getY(), juce::Colours::black.withAlpha (0.10f), r.getRight(), r.getBottom(), false);
    sheen.addColour (0.35, juce::Colours::transparentWhite);
    g.setGradientFill (sheen);
    g.fillPath (shape);
    g.setGradientFill (down (juce::Colours::white.withAlpha (0.45f), juce::Colours::black.withAlpha (0.5f), r));
    g.drawRoundedRectangle (r.reduced (0.6f), corner, 1.2f);
}

void drawRecess (juce::Graphics& g, Area r, float corner, juce::Colour colour)
{
    g.setGradientFill (down (juce::Colours::black.withAlpha (0.55f), juce::Colours::white.withAlpha (0.22f), r));
    g.fillRoundedRectangle (r.expanded (1.4f), corner + 1.4f);
    g.setGradientFill (down (colour.darker (0.5f), colour, r));
    g.fillRoundedRectangle (r, corner);
}

void drawGlass (juce::Graphics& g, Area r, float corner)
{
    drawRecess (g, r.expanded (3.0f), corner + 3.0f, juce::Colour (0xff08090a));
    g.setGradientFill (down (juce::Colour (0xff0a0c0f), juce::Colour (0xff12151a), r));
    g.fillRoundedRectangle (r, corner);
}

void drawReflection (juce::Graphics& g, Area r, float corner)
{
    const juce::Graphics::ScopedSaveState saved (g);
    juce::Path glass, light;
    glass.addRoundedRectangle (r, corner);
    g.reduceClipRegion (glass);
    light.addQuadrilateral (r.getX(), r.getY(), r.getX() + 0.42f * r.getWidth(), r.getY(), r.getX() + 0.30f * r.getWidth(), r.getBottom(), r.getX(), r.getBottom());
    g.setGradientFill (down (juce::Colours::white.withAlpha (0.055f), juce::Colours::white.withAlpha (0.01f), r));
    g.fillPath (light);
}

void drawBolt (juce::Graphics& g, juce::Point<float> centre, float radius)
{
    const auto r = Area (2.0f * radius, 2.0f * radius).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (r.expanded (1.2f).translated (0.0f, 0.6f));
    g.setGradientFill ({ juce::Colour (0xffa4a8ab), r.getX(), r.getY(), juce::Colour (0xff3b3e41), r.getRight(), r.getBottom(), false });
    g.fillEllipse (r);
    juce::Path socket;
    socket.addPolygon (centre, 6, radius * 0.52f, 0.3f);
    g.setColour (juce::Colour (0xff121314));
    g.fillPath (socket);
}

void drawWood (juce::Graphics& g, Area r)
{
    g.setGradientFill (down (juce::Colour (0xff8a5230), juce::Colour (0xff5c3119), r));
    g.fillRoundedRectangle (r, 4.0f);
    const juce::Graphics::ScopedSaveState saved (g);
    juce::Path shape;
    shape.addRoundedRectangle (r, 4.0f);
    g.reduceClipRegion (shape);
    juce::Random random (1974);
    for (auto x = r.getX() - 8.0f; x < r.getRight() + 8.0f; x += 1.0f + 2.2f * random.nextFloat())
    {
        juce::Path vein;
        vein.startNewSubPath (x, r.getY());
        const auto bend = 7.0f * (random.nextFloat() - 0.5f);
        vein.cubicTo (x + bend, r.getY() + 0.3f * r.getHeight(), x - bend, r.getY() + 0.6f * r.getHeight(), x + 0.5f * bend, r.getBottom());
        g.setColour ((random.nextFloat() < 0.7f ? juce::Colour (0xff2c1408) : juce::Colour (0xffc98a5a)).withAlpha (0.10f + 0.22f * random.nextFloat()));
        g.strokePath (vein, juce::PathStrokeType (0.5f + random.nextFloat()));
    }
    g.setGradientFill (juce::ColourGradient::horizontal (juce::Colours::white.withAlpha (0.16f), juce::Colours::black.withAlpha (0.35f), r));
    g.fillRect (r);
}

void drawGlow (juce::Graphics& g, Area r, float corner, juce::Colour colour, float spread)
{
    // A few layers look as soft as a blur, and cost next to nothing.
    constexpr int layers = 5;
    for (int i = 0; i < layers; ++i)
    {
        const auto out = spread * static_cast<float> (layers - i) / static_cast<float> (layers);
        g.setColour (colour.withMultipliedAlpha (0.10f));
        g.fillRoundedRectangle (r.expanded (out), corner + out);
    }
}

void drawLed (juce::Graphics& g, juce::Point<float> centre, float radius, juce::Colour colour, bool on)
{
    const auto r = Area (2.0f * radius, 2.0f * radius).withCentre (centre);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (r.expanded (1.0f));
    if (on)
    {
        g.setGradientFill ({ colour.withAlpha (0.65f), centre, colour.withAlpha (0.0f), centre.translated (3.0f * radius, 0.0f), true });
        g.fillEllipse (r.expanded (2.0f * radius));
        g.setGradientFill ({ juce::Colours::white, centre, colour, centre.translated (radius, 0.0f), true });
    }
    else
        g.setGradientFill ({ colour.withMultipliedBrightness (0.38f), centre.translated (-0.3f * radius, -0.4f * radius), colour.withMultipliedBrightness (0.14f), centre.translated (radius, radius), true });
    g.fillEllipse (r);
}

void drawDigits (juce::Graphics& g, const juce::String& text, int places, Area r, float height, juce::Colour colour, juce::Justification where)
{
    g.setFont (digits (height));
    g.setColour (colour.withAlpha (0.09f));
    g.drawText (juce::String::repeatedString ("8", places), r, where, false);
    g.setColour (colour);
    g.drawText (text.paddedLeft ('!', places), r, where, false); // which this typeface has as a blank of the same width
}

//==============================================================================
void drawKnob (juce::Graphics& g, Area area, const Knob& k, float start, float end, float angle, bool highlighted)
{
    const auto size = juce::jmin (area.getWidth(), area.getHeight());
    const auto centre = area.getCentre();
    const auto outer = 0.5f * size;

    // Printed around it, so that its position can be read
    const auto numMarks = size > 44.0f ? 11 : 7;
    for (int i = 0; i < numMarks; ++i)
    {
        const auto a = start + (end - start) * static_cast<float> (i) / static_cast<float> (numMarks - 1);
        const auto isMain = i == 0 || i == numMarks / 2 || i == numMarks - 1;
        g.setColour (k.marks.withMultipliedAlpha (isMain ? 1.0f : 0.55f));
        g.drawLine ({ centre.getPointOnCircumference (outer * (isMain ? 0.86f : 0.89f), a), centre.getPointOnCircumference (outer * 0.99f, a) }, size > 44.0f ? 1.5f : 1.1f);
    }

    const auto skirt = Area (1.58f * outer, 1.58f * outer).withCentre (centre);
    const auto depth = juce::jmax (1.5f, 0.07f * size);
    g.setGradientFill ({ juce::Colours::black.withAlpha (0.75f), centre.translated (0.0f, depth), juce::Colours::transparentBlack, centre.translated (0.0f, depth + 0.62f * skirt.getWidth()), true });
    g.fillEllipse (skirt.translated (0.0f, depth).expanded (0.12f * size));
    g.setGradientFill ({ k.skirt.brighter (0.5f), skirt.getX(), skirt.getY(), k.skirt.darker (0.6f), skirt.getRight(), skirt.getBottom(), false });
    g.fillEllipse (skirt);

    // Ridges to hold on to
    if (size > 36.0f)
    {
        juce::Path ridges;
        const auto r = 0.5f * skirt.getWidth();
        const auto count = size > 70.0f ? 48 : 30;
        for (int i = 0; i < count; ++i)
        {
            const auto a = angle + 2.0f * pi * static_cast<float> (i) / static_cast<float> (count);
            ridges.addLineSegment ({ centre.getPointOnCircumference (0.86f * r, a), centre.getPointOnCircumference (0.98f * r, a) }, 0.9f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillPath (ridges);
    }

    const auto cap = skirt.reduced (0.15f * skirt.getWidth());
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (cap.expanded (1.0f));
    const auto face = highlighted ? k.cap.brighter (0.18f) : k.cap;
    g.setGradientFill ({ face.brighter (k.isMetal ? 0.35f : 0.32f), cap.getX() + 0.2f * cap.getWidth(), cap.getY(), face.darker (k.isMetal ? 0.45f : 0.4f), cap.getRight() - 0.2f * cap.getWidth(), cap.getBottom(), false });
    g.fillEllipse (cap);
    if (k.isMetal) // turned on a lathe, so it catches the light on two sides
        for (const auto side : { 0.7f, 0.7f + pi })
        {
            juce::Path shine;
            shine.addPieSegment (cap, side - 0.35f, side + 0.35f, 0.0f);
            g.setGradientFill ({ juce::Colours::white.withAlpha (0.05f), centre, juce::Colours::white.withAlpha (0.35f), centre.getPointOnCircumference (0.5f * cap.getWidth(), side), true });
            g.fillPath (shine);
        }
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawEllipse (cap.reduced (0.5f), 1.0f);

    juce::Path pointer;
    const auto w = juce::jmax (2.2f, 0.058f * size), radius = 0.5f * skirt.getWidth();
    pointer.addRoundedRectangle (-0.5f * w, -radius + 0.5f, w, 0.62f * radius, 0.4f * w);
    const auto turn = juce::AffineTransform::rotation (angle).translated (centre);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillPath (pointer, turn.translated (0.8f, 1.0f));
    g.setColour (k.line);
    g.fillPath (pointer, turn);
}

void drawFaderCap (juce::Graphics& g, Area cap, juce::Colour line, bool highlighted)
{
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    for (const auto out : { 4.0f, 2.5f, 1.0f })
        g.fillRoundedRectangle (cap.translated (0.0f, 5.0f).expanded (out), 4.0f + out);

    // It's hollowed out for a fingertip: lit at the bottom edge, and dark just above the line.
    const auto body = highlighted ? juce::Colour (0xff4b4f54) : juce::Colour (0xff3e4146);
    juce::ColourGradient shape = down (body.brighter (0.55f), body.darker (0.8f), cap);
    shape.addColour (0.16, body.brighter (0.1f));
    shape.addColour (0.20, body.darker (0.5f));
    shape.addColour (0.48, body);
    shape.addColour (0.52, body.darker (0.1f));
    shape.addColour (0.80, body.brighter (0.45f));
    shape.addColour (0.84, body.darker (0.3f));
    g.setGradientFill (shape);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (cap, 3.0f, 1.0f);
    g.setColour (line);
    g.fillRect (cap.withSizeKeepingCentre (cap.getWidth() - 2.0f, 2.6f));
}

//==============================================================================
Theme::Theme()
{
    setColour (juce::ResizableWindow::backgroundColourId, chassis);
    setColour (juce::TextButton::buttonColourId, juce::Colour (0xff303337));
    setColour (juce::TextButton::buttonOnColourId, amber);
    setColour (juce::TextButton::textColourOffId, silk);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff17191c));
    setColour (juce::PopupMenu::textColourId, silk);
    setColour (juce::PopupMenu::headerTextColourId, amber);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, amber);
    setColour (juce::PopupMenu::highlightedTextColourId, ink);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xfff3efe4));
    setColour (juce::TooltipWindow::textColourId, ink);
    setColour (juce::BubbleComponent::backgroundColourId, juce::Colour (0xfff3efe4));
    setColour (juce::BubbleComponent::outlineColourId, ink);
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool highlighted, bool isDown)
{
    const auto lit = b.getToggleState();
    auto r = b.getLocalBounds().toFloat().reduced (2.0f, 2.0f).withTrimmedBottom (1.5f);
    const auto corner = juce::jmin (4.0f, 0.2f * r.getHeight());
    const auto fade = b.isEnabled() ? 1.0f : 0.45f;

    g.setColour (juce::Colours::black.withAlpha (0.75f * fade)); // the hole that it sits in
    g.fillRoundedRectangle (r.expanded (1.3f).withTrimmedBottom (-1.5f), corner + 1.3f);
    if (isDown)
        r.translate (0.0f, 1.2f);
    auto c = colour.withMultipliedAlpha (fade);
    if (highlighted)
        c = c.brighter (0.12f);
    juce::ColourGradient face = down (c.brighter (lit ? 0.25f : 0.22f), c.darker (lit ? 0.12f : 0.35f), r);
    face.addColour (0.5, c);
    g.setGradientFill (face);
    g.fillRoundedRectangle (r, corner);
    if (lit) // brightest in the middle, where the lamp is
    {
        g.setGradientFill ({ juce::Colours::white.withAlpha (0.42f), r.getCentre(), juce::Colours::transparentWhite, r.getCentre().translated (0.55f * r.getWidth(), 0.0f), true });
        g.fillRoundedRectangle (r, corner);
    }
    g.setColour (juce::Colours::white.withAlpha ((isDown ? 0.05f : 0.2f) * fade));
    g.drawLine (r.getX() + corner, r.getY() + 0.8f, r.getRight() - corner, r.getY() + 0.8f, 1.0f);
}

void Theme::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool isDown)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (5, 2).translated (0, isDown ? 1 : 0), juce::Justification::centred, b.getHeight() > 50 ? 2 : 1, 0.75f);
}

juce::Font Theme::getSliderPopupFont (juce::Slider&) { return font (18.0f); }
juce::Font Theme::getPopupMenuFont() { return font (19.0f); }
juce::Font Theme::getTextButtonFont (juce::TextButton&, int height) { return font (juce::jlimit (14.0f, 18.0f, static_cast<float> (height) * 0.5f)).withExtraKerningFactor (0.03f); }

void Theme::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawRect (0, 0, width, height);
}
} // namespace look
