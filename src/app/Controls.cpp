#include "Controls.h"

using namespace look;

namespace
{
using Area = juce::Rectangle<float>;
const auto turn = juce::MathConstants<float>::twoPi;
} // namespace

Control::Control (Studio& s, const parts::Knob& k, const Knob& knob, juce::Colour lettering, bool hasName)
    : Slider (RotaryHorizontalVerticalDrag, NoTextBox), studio (s), value (k.value), style (knob), colour (lettering), showsName (hasName)
{
    setUp (k.name, k);
}

Control::Control (Studio& s, const juce::String& name, const parts::Knob& k, juce::Colour line)
    : Slider (LinearVertical, NoTextBox), studio (s), value (k.value), colour (line)
{
    setUp (name, k);
}

void Control::setUp (const juce::String& name, const parts::Knob& k)
{
    setTitle (name);
    setTooltip (k.help);
    setRange (0.0, 1.0);
    setMouseDragSensitivity (180);
    setScrollWheelEnabled (false); // too easy to change something by accident while scrolling
    setMouseClickGrabsKeyboardFocus (false);
    setRepaintsOnMouseActivity (true);
    auto defaults = house::makeBlank().settings;
    setDoubleClickReturnValue (true, static_cast<double> (value (defaults)));
    textFromValueFunction = [isPitch = k.isPitch] (double v)
    {
        if (! isPitch)
            return juce::String (juce::roundToInt (100.0 * v)) + "%";
        const auto semitones = 0.1 * juce::roundToInt (10.0f * house::semitonesOf (static_cast<float> (v)));
        return (semitones > 0.0 ? "+" : "") + juce::String (semitones, 1) + " semitones";
    };
    onDragStart = [this] { studio.beginChange(); };
    onDragEnd = [this]
    {
        if (onTry && ! studio.engine.isPlaying())
            onTry();
    };
    onValueChange = [this]
    {
        studio.change ([this] (house::Settings& settings) { value (settings) = static_cast<float> (getValue()); });
    };
    refresh();
}

void Control::refresh()
{
    if (isMouseButtonDown())
        return; // the hand is quicker
    auto settings = studio.settings();
    setValue (static_cast<double> (value (settings)), juce::dontSendNotification);
}

void Control::parentHierarchyChanged()
{
    Slider::parentHierarchyChanged();
    setPopupDisplayEnabled (true, false, getParentComponent()); // what it's at, while it's being turned
}

void Control::setLook (const Knob& knob, juce::Colour lettering)
{
    style = knob;
    colour = lettering;
    repaint();
}

void Control::paint (juce::Graphics& g)
{
    const auto isHeld = isMouseOverOrDragging();
    auto area = getLocalBounds().toFloat();
    if (isRotary())
    {
        if (showsName)
        {
            g.setColour (colour);
            g.setFont (font (juce::jmin (16.0f, 0.23f * area.getWidth())).withExtraKerningFactor (0.04f));
            g.drawText (getTitle().toUpperCase(), area.removeFromBottom (17.0f), juce::Justification::centred, false);
        }
        const auto size = juce::jmin (area.getWidth(), area.getHeight());
        const auto rotary = getRotaryParameters();
        const auto end = rotary.endAngleRadians, start = rotary.startAngleRadians;
        drawKnob (g, area.withSizeKeepingCentre (size, size), style, start, end, start + static_cast<float> (valueToProportionOfLength (getValue())) * (end - start), isHeld);
    }
    else
        drawFaderCap (g, Area (juce::jmin (46.0f, area.getWidth() - 6.0f), 30.0f).withCentre ({ area.getCentreX(), getPositionOfValue (getValue()) }), colour, isHeld);
}

//==============================================================================
Pad::Pad (Studio& s, house::Part p, int l) : Button (juce::String (parts::of (p).name) + " " + juce::String (l + 1)), studio (s), part (p), loop (l)
{
    setTooltip ("Comes in at the next bar. Press it again to turn it off");
    setTriggeredOnMouseDown (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void Pad::refresh (bool blink)
{
    const auto s = now();
    const auto bright = s == State::on || (s == State::waiting && blink);
    const auto newPicture = parts::pictureOf (studio.settings(), part, loop);
    shown = s;
    if (bright != isBright || newPicture != picture)
        repaint();
    isBright = bright;
    picture = newPicture;
}

Pad::State Pad::now() const
{
    const auto p = static_cast<std::size_t> (part);
    const auto& s = studio.settings();
    const auto isChosen = s.on[p] && s.loop[p] == loop;
    if (studio.engine.currentStep() < 0)
        return isChosen && ! studio.playsTrack() ? State::on : State::off;
    const auto isPlaying = studio.engine.currentBar().loops[p] == loop;
    if (studio.playsTrack() || isChosen == isPlaying)
        return isPlaying ? State::on : State::off;
    return isChosen || ! s.on[p] ? State::waiting : State::off; // about to come in, or to go
}

void Pad::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto colour = parts::of (part).light;
    const auto isEmpty = picture == parts::Picture {};
    const auto r = getLocalBounds().toFloat().reduced (7.0f);

    // The light comes out all round the rubber.
    if (isBright)
        drawGlow (g, r, 6.0f, colour, 7.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r.expanded (2.5f), 7.5f);
    g.setColour (isBright ? colour.brighter (0.35f) : isEmpty ? juce::Colour (0xff3a3d41) : colour.withMultipliedBrightness (0.55f));
    g.drawRoundedRectangle (r.expanded (0.6f), 6.0f, isBright ? 2.6f : 1.8f);

    const auto rubber = juce::Colour (0xff303236).brighter (highlighted ? 0.12f : 0.0f);
    const auto face = r.reduced (1.6f);
    g.setGradientFill (juce::ColourGradient::vertical ((isBright ? rubber.interpolatedWith (colour, 0.62f) : rubber).brighter (down ? 0.0f : 0.14f), isBright ? rubber.interpolatedWith (colour, 0.38f) : rubber.darker (0.35f), face));
    g.fillRoundedRectangle (face, 5.0f);
    if (isBright)
    {
        g.setGradientFill ({ colour.brighter (0.5f).withAlpha (0.55f), face.getCentre(), colour.withAlpha (0.0f), face.getCentre().translated (0.6f * face.getWidth(), 0.0f), true });
        g.fillRoundedRectangle (face, 5.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (down ? 0.04f : 0.14f));
    g.drawLine (face.getX() + 5.0f, face.getY() + 0.8f, face.getRight() - 5.0f, face.getY() + 0.8f, 1.2f);

    auto inside = face.reduced (7.0f, 5.0f);
    g.setColour (isBright ? juce::Colours::white : silk.withAlpha (0.85f));
    g.setFont (font (18.0f));
    g.drawText (juce::String (loop + 1), inside.removeFromTop (18.0f), juce::Justification::centredLeft, false);
    parts::draw (g, picture, part == house::drumPart ? static_cast<int> (house::numDrums) : house::numNotes, inside.withTrimmedTop (4.0f), isBright ? juce::Colours::white : colour.withMultipliedSaturation (0.8f));
}

//==============================================================================
JogWheel::JogWheel (Studio& s) : studio (s), wheel ([this] (juce::Graphics& g)
{
    const auto all = wheel.getLocalBounds().toFloat().reduced (9.0f);
    const auto centre = all.getCentre();
    const auto radius = 0.5f * all.getWidth();
    const auto circle = [&centre] (float r) { return Area (2.0f * r, 2.0f * r).withCentre (centre); };

    for (int i = 0; i < 6; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.13f));
        g.fillEllipse (circle (radius + static_cast<float> (i)).translated (0.0f, 4.0f));
    }
    g.setGradientFill ({ juce::Colour (0xff515559), centre.x, all.getY(), juce::Colour (0xff0d0e0f), centre.x, all.getBottom(), false });
    g.fillEllipse (circle (radius));
    // Dimples round the rim, for a finger to push
    constexpr int dimples = 60;
    for (int i = 0; i < dimples; ++i)
    {
        const auto at = centre.getPointOnCircumference (radius - 7.5f, turn * static_cast<float> (i) / dimples);
        g.setGradientFill ({ juce::Colour (0xff050506), at.x, at.y - 3.4f, juce::Colour (0xff6a6e73), at.x, at.y + 3.6f, false });
        g.fillEllipse (Area (6.6f, 6.6f).withCentre (at));
    }
    g.setColour (juce::Colours::black);
    g.fillEllipse (circle (radius - 15.0f));

    // Spun aluminium: the light goes round it in rays.
    const auto platter = radius - 16.5f;
    constexpr int rays = 240;
    for (int i = 0; i < rays; ++i)
    {
        const auto a = turn * static_cast<float> (i) / rays;
        const auto shine = std::pow (0.5f + 0.5f * std::cos (2.0f * (a - 0.7f)), 3.0f) + 0.35f * std::pow (0.5f + 0.5f * std::cos (2.0f * (a - 2.2f)), 6.0f);
        juce::Path ray;
        ray.addPieSegment (circle (platter), a, a + 1.6f * turn / rays, 0.0f);
        g.setColour (juce::Colour (0xff25272a).interpolatedWith (juce::Colour (0xff85898e), juce::jmin (1.0f, 0.75f * shine)));
        g.fillPath (ray);
    }
    for (auto r = 0.5f * radius; r < platter; r += 2.6f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.10f));
        g.drawEllipse (circle (r), 0.8f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.drawEllipse (circle (platter), 1.0f);
    g.setColour (juce::Colour (0xff050607));
    g.fillEllipse (circle (0.5f * radius + 4.0f));
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawEllipse (circle (0.5f * radius + 4.0f), 1.0f);
})
{
    setTooltip ("Turn it to move through the track");
    addAndMakeVisible (wheel);
    addAndMakeVisible (display);
}

void JogWheel::resized()
{
    wheel.setBounds (getLocalBounds());
    const auto size = juce::roundToInt (0.5f * static_cast<float> (getWidth() - 18));
    display.setBounds (getLocalBounds().withSizeKeepingCentre (size, size));
}

float JogWheel::angleOf (const juce::MouseEvent& e) const { return getLocalBounds().toFloat().getCentre().getAngleToPoint (e.position); }

void JogWheel::refresh()
{
    const auto step = studio.engine.currentStep(), bar = studio.engine.currentBar().number;
    const auto time = juce::Time::getMillisecondCounterHiRes();
    if (step != display.step)
        stepStarted = time;
    // The engine tells which step it's at, and the clock how far through it.
    const auto inStep = juce::jlimit (0.0, 1.0, (time - stepStarted) * static_cast<double> (studio.settings().bpm) / 15000.0);
    const auto where = step < 0 ? 0.0f : (static_cast<float> (step) + static_cast<float> (inStep)) / static_cast<float> (house::numSteps);
    if (step != display.step || bar != display.bar || ! juce::exactlyEqual (where, display.through))
        display.repaint();
    display.step = step;
    display.bar = bar;
    display.through = where;
}

void JogWheel::mouseDown (const juce::MouseEvent& e)
{
    lastAngle = angleOf (e);
    rest = 0.0f;
    target = studio.engine.currentBar().number;
}

void JogWheel::mouseDrag (const juce::MouseEvent& e)
{
    if (studio.isRecording())
        return;
    const auto angle = angleOf (e);
    auto moved = angle - std::exchange (lastAngle, angle);
    moved -= turn * std::round (moved / turn);
    rest += moved * 16.0f / turn; // sixteen bars for every turn
    if (const auto bars = static_cast<int> (rest); bars != 0)
    {
        rest -= static_cast<float> (bars);
        target = juce::jlimit (0, house::numBars - 1, target + bars);
        studio.engine.seek (target);
    }
}

void JogWheel::Display::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat().reduced (1.0f);
    const auto centre = all.getCentre();
    const auto radius = 0.5f * all.getWidth();
    g.setGradientFill ({ juce::Colour (0xff14181d), centre, juce::Colour (0xff07090b), centre.translated (radius, 0.0f), true });
    g.fillEllipse (all);
    for (int i = 0; i < house::numSteps; ++i)
    {
        juce::Path part;
        const auto a = turn * static_cast<float> (i) / house::numSteps;
        part.addCentredArc (centre.x, centre.y, radius - 6.0f, radius - 6.0f, 0.0f, a + 0.04f, a + turn / house::numSteps - 0.04f, true);
        const auto colour = i % 4 == 0 ? amber : ice;
        g.setColour (step >= 0 && i <= step ? colour : colour.withAlpha (0.16f));
        g.strokePath (part, juce::PathStrokeType (5.0f));
    }
    g.setColour (juce::Colours::white);
    g.drawLine ({ centre.getPointOnCircumference (radius - 14.0f, turn * through), centre.getPointOnCircumference (radius - 1.0f, turn * through) }, 3.0f);
    g.setColour (faint);
    g.setFont (font (14.0f).withExtraKerningFactor (0.1f));
    g.drawText ("BAR", all.withSizeKeepingCentre (60.0f, 16.0f).translated (0.0f, -21.0f), juce::Justification::centred, false);
    drawDigits (g, juce::String (bar + 1), 3, all.translated (0.0f, 6.0f), 25.0f, juce::Colours::white);
}

//==============================================================================
void RoundButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto all = getLocalBounds().toFloat();
    const auto centre = all.getCentre();
    const auto radius = 0.5f * juce::jmin (all.getWidth(), all.getHeight()) - 9.0f;
    const auto circle = [&centre] (float r) { return Area (2.0f * r, 2.0f * r).withCentre (centre); };
    const auto lit = getToggleState() || down;

    if (lit)
    {
        g.setGradientFill ({ colour.withAlpha (0.6f), centre, colour.withAlpha (0.0f), centre.translated (radius + 9.0f, 0.0f), true });
        g.fillEllipse (circle (radius + 9.0f));
    }
    g.setColour (juce::Colour (0xff08090a));
    g.fillEllipse (circle (radius));
    g.setColour (lit ? colour.brighter (0.4f) : colour.withMultipliedBrightness (highlighted ? 0.85f : 0.62f));
    g.drawEllipse (circle (radius - 4.0f), lit ? 4.0f : 3.0f);
    const auto face = circle (radius - 9.0f);
    g.setGradientFill ({ juce::Colour (down ? 0xff33363a : 0xff64696e), face.getX(), face.getY(), juce::Colour (0xff1b1d1f), face.getRight(), face.getBottom(), false });
    g.fillEllipse (face);
    g.setGradientFill ({ juce::Colour (0xff2b2e31), centre.x, face.getY(), juce::Colour (down ? 0xff33363a : 0xff44484c), centre.x, face.getBottom(), false });
    g.fillEllipse (face.reduced (2.5f)); // slightly hollow

    g.setColour (lit ? juce::Colours::white : silk);
    if (sign == Sign::cue)
    {
        g.setFont (font (23.0f).withExtraKerningFactor (0.06f));
        g.drawText ("CUE", face, juce::Justification::centred, false);
        return;
    }
    // The sign that's on every deck: a triangle and two bars
    juce::Path marks;
    marks.addTriangle (centre.x - 15.0f, centre.y - 9.0f, centre.x - 15.0f, centre.y + 9.0f, centre.x + 1.0f, centre.y);
    marks.addRectangle (centre.x + 5.0f, centre.y - 9.0f, 4.0f, 18.0f);
    marks.addRectangle (centre.x + 12.0f, centre.y - 9.0f, 4.0f, 18.0f);
    g.fillPath (marks);
}

//==============================================================================
juce::Rectangle<int> StepGrid::cell (int row, int step) const
{
    // A little more space between the beats
    const auto between = 7;
    const auto unit = static_cast<float> (getWidth() - 3 * between + gap) / house::numSteps, tall = static_cast<float> (getHeight() - lightsHeight + gap) / static_cast<float> (juce::jmax (1, numRows));
    const auto x = [&] (int s) { return juce::roundToInt (unit * static_cast<float> (s)) + between * (step / 4); };
    const auto y = [&] (int r) { return lightsHeight + juce::roundToInt (tall * static_cast<float> (r)); };
    return juce::Rectangle<int>::leftTopRightBottom (x (step), y (row), x (step + 1) - gap, y (row + 1) - gap);
}

void StepGrid::refresh (int s)
{
    shown.resize (static_cast<std::size_t> (numRows * house::numSteps), -1);
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            if (const auto value = get (row, step); std::exchange (shown[static_cast<std::size_t> (row * house::numSteps + step)], value) != value)
                repaint (cell (row, step).expanded (gap));
    if (const auto before = std::exchange (now, s); before != s)
        for (const auto changed : { before, s })
            if (changed >= 0)
                repaint (cell (0, changed).withTop (0).withBottom (getHeight()).expanded (gap, 0));
}

void StepGrid::drawKey (juce::Graphics& g, Area r, juce::Colour key, int value, bool isNow) const
{
    const auto on = value > 0;
    const auto isTall = r.getHeight() > 34.0f;
    if (on)
        drawGlow (g, r, 3.5f, lamp, isNow ? 5.0f : 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); // the slot
    g.fillRoundedRectangle (r, 3.5f);

    auto cap = r.reduced (1.4f).withTrimmedBottom (isTall ? 2.4f : 1.0f);
    auto c = on ? lamp.interpolatedWith (juce::Colours::white, value == 2 ? 0.30f : 0.04f) : key.withMultipliedBrightness (0.82f);
    if (isNow)
        c = c.interpolatedWith (juce::Colours::white, on ? 0.45f : 0.22f);
    juce::ColourGradient plastic = juce::ColourGradient::vertical (c.brighter (0.22f), c.darker (0.22f), cap);
    plastic.addColour (0.12, c.brighter (0.05f));
    plastic.addColour (0.80, c.darker (0.04f));
    g.setGradientFill (plastic);
    g.fillRoundedRectangle (cap, 3.0f);
    if (on)
    {
        g.setGradientFill ({ juce::Colours::white.withAlpha (0.40f), cap.getCentre(), juce::Colours::transparentWhite, cap.getCentre().translated (0.62f * cap.getWidth(), 0.0f), true });
        g.fillRoundedRectangle (cap, 3.0f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.38f));
    g.drawLine (cap.getX() + 3.0f, cap.getY() + 0.8f, cap.getRight() - 3.0f, cap.getY() + 0.8f, 1.0f);

    // Two small lamps. One is a hit, and both are a loud one.
    if (isTall)
        for (int i = 0; i < 2; ++i)
        {
            const auto window = Area (8.0f, 4.0f).withCentre ({ cap.getCentreX() + (i == 0 ? -6.0f : 6.0f), cap.getY() + 9.0f });
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.fillRoundedRectangle (window.expanded (1.0f), 2.0f);
            g.setColour (value > i ? juce::Colours::white : hot.withMultipliedBrightness (0.35f));
            g.fillRoundedRectangle (window, 1.5f);
        }
    else if (value == 2)
    {
        g.setColour (ink);
        g.fillEllipse (Area (6.0f, 6.0f).withCentre (cap.getCentre()));
    }
}

void StepGrid::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds();
    g.setFont (font (13.0f));
    for (int step = 0; step < house::numSteps; ++step)
    {
        const auto column = cell (0, step).withTop (0).withBottom (getHeight());
        if (! clip.intersects (column.expanded (gap, 0)))
            continue;
        const auto top = column.withHeight (lightsHeight).toFloat();
        g.setColour (lettering.withMultipliedAlpha (step % 4 == 0 ? 1.0f : 0.6f));
        g.drawText (juce::String (step + 1), top.withTrimmedRight (0.5f * top.getWidth()).withTrimmedBottom (4.0f), juce::Justification::centredRight, false);
        drawLed (g, { top.getX() + 0.72f * top.getWidth(), top.getCentreY() - 2.0f }, 3.4f, hot, step == now);
        for (int row = 0; row < numRows; ++row)
            if (const auto r = cell (row, step); clip.intersects (r.expanded (gap)))
                drawKey (g, r.toFloat(), keys[static_cast<std::size_t> (step / 4)], get (row, step), step == now);
    }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    lastRow = lastStep = -1;
    painting = -1;
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            if (cell (row, step).expanded (gap / 2).contains (e.getPosition()))
            {
                // The rest of the drag does the same as this first click.
                begin();
                const auto value = get (row, step);
                painting = e.mods.isPopupMenu() ? (value == 2 ? 1 : 2) : value == 0 ? 1 : 0;
                paintAt (e.getPosition());
                return;
            }
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (painting >= 0)
        paintAt (e.getPosition());
}

void StepGrid::paintAt (juce::Point<int> p)
{
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            if (cell (row, step).expanded (gap / 2).contains (p) && (row != lastRow || step != lastStep))
            {
                // A quick movement skips over buttons, so the ones on the way there are painted too.
                const auto isInLine = row == lastRow && lastStep >= 0;
                for (auto s = isInLine ? lastStep : step; s != step; s += s < step ? 1 : -1)
                    if (s != lastStep)
                        set (row, s, painting);
                set (row, step, painting);
                lastRow = row;
                lastStep = step;
                refresh (now); // straight away, under the finger
                return;
            }
}

//==============================================================================
Switch::Switch (const juce::StringArray& names, juce::Colour colour, int inRow)
    : perRow (inRow > 0 ? inRow : names.size())
{
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (names[i]));
        b->setColour (juce::TextButton::buttonOnColourId, colour);
        b->setMouseClickGrabsKeyboardFocus (false);
        b->onClick = [this, i] { onChoose (i); };
        addAndMakeVisible (b);
    }
}

void Switch::choose (int chosen)
{
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == chosen, juce::dontSendNotification);
}

void Switch::resized()
{
    for (int i = 0; i < buttons.size(); ++i)
    {
        const auto rows = (buttons.size() + perRow - 1) / perRow, row = i / perRow, column = i % perRow;
        const auto inThisRow = juce::jmin (perRow, buttons.size() - row * perRow); // which fill it
        const auto x = getWidth() * column / inThisRow, y = getHeight() * row / rows;
        buttons[i]->setBounds (x, y, getWidth() * (column + 1) / inThisRow - x, getHeight() * (row + 1) / rows - y);
    }
}

//==============================================================================
void Meter::push (float peak)
{
    // Falls equally fast however often it's asked.
    const auto time = juce::Time::getMillisecondCounterHiRes();
    const auto passed = juce::jlimit (0.0, 200.0, time - std::exchange (last, time));
    level = juce::jmax (peak, level * static_cast<float> (std::exp (-passed / 170.0)));
    const auto db = 20.0f * std::log10 (juce::jmax (0.0001f, level));
    if (const auto lights = juce::jlimit (0, numLights, static_cast<int> (std::ceil ((db + 36.0f) / 2.6f))); std::exchange (lit, lights) != lights)
        repaint();
}

void Meter::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff060707));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 2.5f);
    const auto h = static_cast<float> (getHeight() - 4) / numLights;
    for (int i = 0; i < numLights; ++i)
    {
        const auto colour = i >= 13 ? hot : i >= 10 ? amber : go;
        const auto r = Area (2.5f, 2.0f + h * static_cast<float> (numLights - 1 - i), static_cast<float> (getWidth()) - 5.0f, h - 2.0f);
        g.setColour (i < lit ? colour : colour.withMultipliedBrightness (0.16f));
        g.fillRoundedRectangle (r, 1.0f);
        if (i < lit)
        {
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRect (r.reduced (2.0f, 0.3f * r.getHeight()));
        }
    }
}
