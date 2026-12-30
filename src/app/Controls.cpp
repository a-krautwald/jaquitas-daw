#include "Controls.h"

using namespace look;

Control::Control (Studio& s, Kind kind, const juce::String& name, const juce::String& help, juce::Colour light, juce::Colour lettering, Value v)
    : Slider (kind == Kind::knob ? RotaryHorizontalVerticalDrag : LinearVertical, NoTextBox), studio (s), value (std::move (v))
{
    setName (kind == Kind::knob ? name : juce::String());
    setTitle (name);
    setTooltip (help);
    setRange (0.0, 1.0);
    setColour (rotarySliderFillColourId, light);
    setColour (textBoxTextColourId, lettering);
    setMouseDragSensitivity (160);
    setScrollWheelEnabled (false); // too easy to change something by accident while scrolling
    setMouseClickGrabsKeyboardFocus (false);
    auto defaults = house::makeTemplate (0).settings;
    setDoubleClickReturnValue (true, static_cast<double> (value (defaults)));
    onDragStart = [this] { studio.beginChange(); };
    onValueChange = [this]
    {
        studio.change ([this] (house::Settings& settings) { value (settings) = static_cast<float> (getValue()); });
    };
    refresh();
}

void Control::refresh()
{
    auto settings = studio.settings();
    setValue (static_cast<double> (value (settings)), juce::dontSendNotification);
}

//==============================================================================
Pad::Pad (const juce::String& name, juce::Colour c) : Button (name), colour (c)
{
    setTooltip ("Comes in at the next bar. Press it again to turn it off");
    setTriggeredOnMouseDown (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void Pad::setState (State s, bool blink)
{
    const auto bright = s == State::on || (s == State::waiting && blink);
    shown = s;
    if (std::exchange (isBright, bright) != bright)
        repaint();
}

Pad::State Pad::stateOf (Studio& studio, house::Part part, int loop)
{
    const auto& s = studio.settings();
    const auto isChosen = s.on[part] && s.loop[part] == loop;
    if (studio.engine.currentStep() < 0)
        return isChosen && ! studio.playsTrack() ? State::on : State::off;
    const auto isPlaying = studio.engine.currentBar().loops[part] == loop;
    if (studio.playsTrack() || isChosen == isPlaying)
        return isPlaying ? State::on : State::off;
    return isChosen || ! s.on[part] ? State::waiting : State::off; // about to come in, or to go
}

void Pad::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().withTrimmedBottom (3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 6.0f);
    if (down)
        r.translate (0.0f, 1.5f);
    const auto face = isBright ? colour : colour.interpolatedWith (juce::Colour (0xff17191b), highlighted ? 0.6f : 0.7f);
    g.setColour (face);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (isBright ? juce::Colours::white.withAlpha (0.6f) : colour.darker (0.35f));
    g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, hasKeyboardFocus (false) ? 3.0f : 2.0f);
    g.setColour (isBright ? ink : juce::Colours::white);
    g.setFont (font (20.0f));
    g.drawText (getName(), r, juce::Justification::centred, false);
}

//==============================================================================
float JogWheel::angleOf (const juce::MouseEvent& e) const { return getLocalBounds().toFloat().getCentre().getAngleToPoint (e.position); }

void JogWheel::refresh()
{
    const auto newStep = studio.engine.currentStep(), newBar = studio.engine.currentBar().number;
    if (newStep != step || newBar != bar)
        repaint();
    step = newStep;
    bar = newBar;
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
    moved -= juce::MathConstants<float>::twoPi * std::round (moved / juce::MathConstants<float>::twoPi);
    turned += moved;
    rest += moved * 16.0f / juce::MathConstants<float>::twoPi; // sixteen bars for every turn
    if (const auto bars = static_cast<int> (rest); bars != 0)
    {
        rest -= static_cast<float> (bars);
        target = juce::jlimit (0, house::numBars - 1, target + bars);
        studio.engine.seek (target);
    }
    repaint();
}

void JogWheel::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat().reduced (4.0f);
    const auto centre = all.getCentre();
    const auto radius = 0.5f * all.getWidth();
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (all.translated (0.0f, 4.0f));
    g.setGradientFill ({ juce::Colour (0xff45494c), centre.x, all.getY(), juce::Colour (0xff1b1d1f), centre.x, all.getBottom(), false });
    g.fillEllipse (all);
    g.setColour (juce::Colour (0xff777b7f));
    g.drawEllipse (all, 2.0f);
    for (int i = 0; i < house::numSteps; ++i)
    {
        const auto angle = juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (house::numSteps);
        drawLed (g, centre.getPointOnCircumference (radius - 13.0f, angle), i % 4 == 0 ? 5.5f : 3.5f, i % 4 == 0 ? amber : go, i == step);
    }

    const auto platter = all.reduced (26.0f);
    g.setGradientFill ({ juce::Colour (0xff2d3032), centre.x, platter.getY(), juce::Colour (0xff232527), centre.x, platter.getBottom(), false });
    g.fillEllipse (platter);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    for (auto r = platter.reduced (6.0f); r.getWidth() > 0.55f * platter.getWidth(); r = r.reduced (5.0f))
        g.drawEllipse (r, 1.0f);
    juce::Path mark;
    mark.addRoundedRectangle (-3.5f, -0.5f * platter.getHeight() + 5.0f, 7.0f, platter.getHeight() * 0.2f, 3.0f);
    g.setColour (paper);
    g.fillPath (mark, juce::AffineTransform::rotation (turned + juce::MathConstants<float>::twoPi * static_cast<float> (bar) / 16.0f).translated (centre));

    const auto label = platter.withSizeKeepingCentre (platter.getWidth() * 0.48f, platter.getWidth() * 0.48f);
    g.setColour (juce::Colour (0xff0b0c0d));
    g.fillEllipse (label);
    g.setColour (juce::Colour (0xff6d7175));
    g.drawEllipse (label, 2.0f);
    g.setColour (juce::Colours::white);
    g.setFont (font (17.0f));
    g.drawText ("Bar", label.translated (0.0f, -13.0f), juce::Justification::centred, false);
    g.setFont (font (26.0f));
    g.drawText (juce::String (bar + 1), label.translated (0.0f, 8.0f), juce::Justification::centred, false);
}

void RoundButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto all = getLocalBounds().toFloat();
    const auto size = juce::jmin (all.getWidth(), all.getHeight()) - 18.0f;
    const auto face = all.withSizeKeepingCentre (size, size);
    const auto lit = getToggleState();
    if (lit)
    {
        g.setGradientFill ({ colour.withAlpha (0.7f), face.getCentre(), colour.withAlpha (0.0f), face.getCentre().translated (0.5f * size + 9.0f, 0.0f), true });
        g.fillEllipse (face.expanded (9.0f));
    }
    g.setColour (juce::Colour (0xff0e0f10));
    g.fillEllipse (face.expanded (6.0f));
    g.setColour (lit ? colour.brighter (0.3f) : colour.withMultipliedBrightness (highlighted ? 0.95f : 0.8f));
    g.drawEllipse (face.expanded (4.0f), hasKeyboardFocus (false) ? 5.0f : 3.0f);
    g.setGradientFill ({ juce::Colour (down ? 0xff34383b : 0xff555a5e), face.getCentreX(), face.getY(), juce::Colour (0xff1c1e20), face.getCentreX(), face.getBottom(), false });
    g.fillEllipse (face);
    g.setColour (juce::Colours::white);
    g.setFont (font (22.0f));
    g.drawText (getButtonText(), face, juce::Justification::centred, false);
}

//==============================================================================
juce::Rectangle<int> StepGrid::cell (int row, int step) const
{
    const auto edge = [] (int size, int i, int count) { return size * i / count; };
    const auto x = edge (getWidth() + gap, step, house::numSteps), y = edge (getHeight() + gap, row, numRows);
    return { x, y, edge (getWidth() + gap, step + 1, house::numSteps) - gap - x, edge (getHeight() + gap, row + 1, numRows) - gap - y };
}

void StepGrid::setStep (int s)
{
    if (const auto before = std::exchange (now, s); before != s)
        for (const auto changed : { before, s })
            if (changed >= 0)
                repaint (cell (0, changed).withBottom (getHeight()));
}

void StepGrid::paint (juce::Graphics& g)
{
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
        {
            const auto r = cell (row, step).toFloat();
            if (! g.getClipBounds().toFloat().intersects (r))
                continue;
            const auto value = get (row, step);
            const auto off = juce::Colour (step / 4 % 2 == 0 ? 0xff46423d : 0xff6b665f);
            const auto c = value == 0 ? off : value == 1 ? colour : colour.brighter (0.9f);
            g.setGradientFill (juce::ColourGradient::vertical (c.brighter (0.18f), c.darker (0.12f), r));
            g.fillRoundedRectangle (r, 3.0f);
            if (value == 2)
            {
                g.setColour (colour.darker (0.2f));
                g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (r.getCentre()));
            }
            if (step == now)
            {
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (r.reduced (1.0f), 3.0f, 2.0f);
            }
        }
}

void StepGrid::mouseDown (const juce::MouseEvent& e)
{
    lastRow = lastStep = -1;
    painting = -1;
    begin();
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            if (cell (row, step).expanded (gap / 2).contains (e.getPosition()))
            {
                // The rest of the drag does the same as this first click.
                const auto value = get (row, step);
                painting = e.mods.isPopupMenu() ? (value == 2 ? 1 : 2) : value == 0 ? 1 : 0;
                paintAt (e.getPosition());
                return;
            }
}

void StepGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (painting < 0)
        return;
    paintAt (e.getPosition());
}

void StepGrid::paintAt (juce::Point<int> p)
{
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            if (cell (row, step).contains (p) && (row != lastRow || step != lastStep))
            {
                // A quick movement skips over buttons, so the ones on the way there are painted too.
                const auto isInLine = row == lastRow && lastStep >= 0;
                for (auto s = isInLine ? lastStep : step; s != step; s += s < step ? 1 : -1)
                    if (s != lastStep)
                        set (row, s, painting);
                set (row, step, painting);
                lastRow = row;
                lastStep = step;
                repaint();
                return;
            }
}

//==============================================================================
Switch::Switch (const juce::StringArray& names, juce::Colour colour)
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
        const auto x = getWidth() * i / buttons.size();
        buttons[i]->setBounds (x, 0, getWidth() * (i + 1) / buttons.size() - x - 2, getHeight());
    }
}

//==============================================================================
void Meter::push (float peak)
{
    const auto next = juce::jmax (peak, level * 0.82f);
    if (std::abs (next - level) > 0.002f)
        repaint();
    level = next < 0.001f ? 0.0f : next;
}

void Meter::paint (juce::Graphics& g)
{
    constexpr int lights = 12;
    const auto db = 20.0f * std::log10 (juce::jmax (0.001f, level));
    for (int i = 0; i < lights; ++i)
    {
        const auto top = getHeight() * (lights - 1 - i) / lights, bottom = getHeight() * (lights - i) / lights;
        const auto colour = i >= 11 ? juce::Colour (0xffff3d24) : i >= 9 ? juce::Colour (0xffffc933) : juce::Colour (0xff58d34a);
        g.setColour (db > -33.0f + 3.0f * static_cast<float> (i) ? colour : colour.withMultipliedBrightness (0.22f));
        g.fillRect (juce::Rectangle<int> (0, top + 1, getWidth(), bottom - top - 2));
    }
}
