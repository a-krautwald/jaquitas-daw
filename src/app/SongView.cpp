#include "SongView.h"

using namespace look;

SongView::SongView (Studio& s) : studio (s), lanes ([this] (juce::Graphics& g) { paintLanes (g); })
{
    setTooltip ("Click a lane to put in the loop that's chosen for that part, and again to take it out. Click the top row to move there");
    addAndMakeVisible (lanes);
    addAndMakeVisible (needle);
}

float SongView::xOf (float bar) const { return static_cast<float> (names) + static_cast<float> (getWidth() - names - 8) * bar / static_cast<float> (house::numBars); }

juce::Rectangle<int> SongView::block (int part, int index) const
{
    const auto height = (getHeight() - header - 6) / house::numParts;
    const auto left = juce::roundToInt (xOf (static_cast<float> (index * Studio::barsInBlock))), right = juce::roundToInt (xOf (static_cast<float> ((index + 1) * Studio::barsInBlock)));
    return { left, header + part * height, right - left, height };
}

void SongView::resized() { lanes.setBounds (getLocalBounds()); }

void SongView::refresh()
{
    Pictures now {};
    for (std::size_t part = 0; part < now.size(); ++part)
        for (std::size_t loop = 0; loop < now[part].size(); ++loop)
            now[part][loop] = parts::pictureOf (studio.settings(), static_cast<house::Part> (part), static_cast<int> (loop));
    if (now != pictures || song != studio.settings().song)
        lanes.repaint();
    pictures = now;
    song = studio.settings().song;

    // While the loops repeat, it waits at its place in the track.
    const auto step = studio.engine.mode() == house::Engine::Mode::loop ? 0 : juce::jmax (0, studio.engine.currentStep());
    const auto at = static_cast<float> (studio.engine.currentBar().number) + static_cast<float> (step) / house::numSteps;
    needle.setBounds (juce::roundToInt (xOf (at)) - 6, 0, 13, getHeight());
    if (std::exchange (needle.isRecording, studio.isRecording()) != studio.isRecording())
        needle.repaint();
}

void SongView::Needle::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const auto colour = isRecording ? hot : juce::Colours::white;
    g.setColour (colour.withAlpha (0.18f));
    g.fillRect (r.withSizeKeepingCentre (7.0f, r.getHeight()));
    g.setColour (colour);
    g.fillRect (r.withSizeKeepingCentre (2.0f, r.getHeight()));
    juce::Path ends;
    ends.addTriangle (r.getCentreX() - 6.0f, 0.0f, r.getCentreX() + 6.0f, 0.0f, r.getCentreX(), 8.0f);
    ends.addTriangle (r.getCentreX() - 6.0f, r.getBottom(), r.getCentreX() + 6.0f, r.getBottom(), r.getCentreX(), r.getBottom() - 8.0f);
    g.fillPath (ends);
}

void SongView::paintLanes (juce::Graphics& g) const
{
    using Area = juce::Rectangle<float>;
    const auto all = getLocalBounds().toFloat().reduced (4.0f, 0.0f).withTrimmedTop (1.0f).withTrimmedBottom (4.0f);
    drawGlass (g, all, 4.0f);

    const auto phrases = house::phrasesOf (song);
    for (int p = 0; p < house::numPhrases;)
    {
        // Neighbours of the same kind are one phrase on the screen.
        auto end = p + 1;
        const auto phrase = phrases[static_cast<std::size_t> (p)];
        while (end < house::numPhrases && phrases[static_cast<std::size_t> (end)] == phrase)
            ++end;
        const auto area = Area::leftTopRightBottom (xOf (static_cast<float> (p * house::barsInPhrase)), 5.0f, xOf (static_cast<float> (end * house::barsInPhrase)) - 2.0f, static_cast<float> (header) - 4.0f);
        const auto name = parts::lookOf (phrase);
        g.setColour (phrase == house::Phrase::none ? juce::Colours::white.withAlpha (0.05f) : name.colour);
        g.fillRoundedRectangle (area, 1.5f);
        g.setColour (juce::Colours::white);
        g.setFont (font (14.0f).withExtraKerningFactor (0.05f));
        g.drawText (juce::String (name.name).toUpperCase(), area.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
        p = end;
    }

    // How much happens in every beat of each loop, as the height of a wave
    std::array<std::array<std::array<float, 4>, house::numLoops>, house::numParts> waves {};
    for (std::size_t part = 0; part < waves.size(); ++part)
        for (std::size_t loop = 0; loop < waves[part].size(); ++loop)
            for (std::size_t i = 0; i < 4; ++i)
            {
                auto height = 0.0f;
                for (std::size_t row = 0; row < pictures[part][loop].size(); ++row)
                    if ((pictures[part][loop][row] >> (4 * i) & 15) != 0)
                        height += part == house::drumPart ? (row == house::kick ? 0.4f : 0.15f) : 0.4f;
                waves[part][loop][i] = juce::jmin (1.0f, 0.12f + height);
            }

    for (int part = 0; part < house::numParts; ++part)
    {
        const auto& look = parts::of (static_cast<house::Part> (part));
        const auto row = block (part, 0).toFloat();
        g.setColour (look.light);
        g.fillRoundedRectangle ({ 12.0f, row.getY() + 5.0f, 3.0f, row.getHeight() - 10.0f }, 1.5f);
        g.setColour (silk);
        g.setFont (font (16.0f).withExtraKerningFactor (0.04f));
        g.drawText (juce::String (look.name).toUpperCase(), row.withX (20.0f).withWidth (names - 22.0f), juce::Justification::centredLeft, false);
        const auto& bars = song[static_cast<std::size_t> (part)];
        for (int i = 0; i < numBlocks; ++i)
        {
            g.setColour (juce::Colours::white.withAlpha (i / 2 % 2 == 0 ? 0.075f : 0.045f));
            g.fillRect (block (part, i).toFloat().reduced (0.0f, 1.5f).withTrimmedRight (1.5f));
        }
        for (int b = 0; b < house::numBars;)
        {
            const auto loop = bars[static_cast<std::size_t> (b)];
            auto end = b + 1;
            while (end < house::numBars && bars[static_cast<std::size_t> (end)] == loop)
                ++end;
            if (loop >= 0)
            {
                const auto clip = Area::leftTopRightBottom (xOf (static_cast<float> (b)), row.getY() + 1.5f, xOf (static_cast<float> (end)) - 1.5f, row.getBottom() - 1.5f);
                g.setGradientFill (juce::ColourGradient::vertical (look.light.withAlpha (0.36f), look.light.withAlpha (0.20f), clip));
                g.fillRoundedRectangle (clip, 2.5f);
                juce::RectangleList<float> wave;
                const auto w = (xOf (1.0f) - xOf (0.0f)) / 4.0f;
                for (int bar = b; bar < end; ++bar)
                    for (std::size_t i = 0; i < 4; ++i)
                        wave.addWithoutMerging (Area (0.62f * w, waves[static_cast<std::size_t> (part)][static_cast<std::size_t> (loop)][i] * (clip.getHeight() - 5.0f))
                                                    .withCentre ({ xOf (static_cast<float> (bar)) + w * (static_cast<float> (i) + 0.5f), clip.getCentreY() }));
                g.setColour (look.light);
                {
                    const juce::Graphics::ScopedSaveState saved (g);
                    g.reduceClipRegion (clip.toNearestInt());
                    g.fillRectList (wave);
                }
                g.setColour (look.light.brighter (0.4f));
                g.drawRoundedRectangle (clip.reduced (0.5f), 2.5f, 1.0f);
                const auto tag = clip.withWidth (14.0f).reduced (1.0f);
                g.setColour (juce::Colour (0xff0a0c0f).withAlpha (0.85f));
                g.fillRoundedRectangle (tag, 2.0f);
                g.setColour (juce::Colours::white);
                g.setFont (font (15.0f));
                g.drawText (juce::String (loop + 1), tag, juce::Justification::centred, false);
            }
            b = end;
        }
    }
    if (house::lengthOf (song) == 0)
    {
        g.setColour (faint);
        g.setFont (font (18.0f));
        g.drawText ("Your track goes here. Click in a lane to place the loop you're working on, or press Record and play the pads", all.withTrimmedLeft (names).withTrimmedTop (header), juce::Justification::centred, false);
    }
    drawReflection (g, all, 4.0f);
}

void SongView::mouseDown (const juce::MouseEvent& e)
{
    lane = last = -1;
    if (studio.isRecording() || e.x < names)
        return;
    if (e.y < header)
    {
        const auto chosen = (e.x - names) * numBlocks / (getWidth() - names - 8);
        studio.engine.seek (juce::jlimit (0, numBlocks - 1, chosen) * Studio::barsInBlock);
        return;
    }
    for (int part = 0; part < house::numParts; ++part)
        for (int i = 0; i < numBlocks; ++i)
            if (block (part, i).contains (e.getPosition()))
            {
                const auto loop = studio.settings().loop[static_cast<std::size_t> (part)];
                const auto& bars = studio.settings().song[static_cast<std::size_t> (part)];
                const auto start = bars.begin() + i * Studio::barsInBlock;
                // The rest of the drag does the same as this first click.
                painting = std::all_of (start, start + Studio::barsInBlock - 1, [loop] (auto b) { return b == loop; }) ? -1 : loop;
                lane = part;
                studio.beginChange();
                paintAt (e.getPosition());
                return;
            }
}

void SongView::mouseDrag (const juce::MouseEvent& e)
{
    if (lane >= 0)
        paintAt (e.getPosition());
}

void SongView::paintAt (juce::Point<int> p)
{
    const auto index = juce::jlimit (0, numBlocks - 1, juce::roundToInt (std::floor (static_cast<float> ((p.x - names) * numBlocks) / static_cast<float> (getWidth() - names - 8))));
    if (index == last)
        return;
    const auto from = last < 0 ? index : last;
    for (int i = juce::jmin (from, index); i <= juce::jmax (from, index); ++i)
        studio.setBlock (static_cast<house::Part> (lane), i, painting);
    last = index;
    refresh();
}
