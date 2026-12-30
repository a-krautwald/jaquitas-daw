#include "SongView.h"

using namespace look;

SongView::SongView (Studio& s) : studio (s)
{
    setTooltip ("Click a block to put in the loop that's chosen for that part, and again to take it out. Click the top row to move there");
}

float SongView::xOf (int b) const { return static_cast<float> (names) + static_cast<float> ((getWidth() - names) * b) / static_cast<float> (house::numBars); }

juce::Rectangle<int> SongView::block (int part, int index) const
{
    const auto height = (getHeight() - header) / house::numParts;
    const auto left = juce::roundToInt (xOf (index * Studio::barsInBlock)), right = juce::roundToInt (xOf ((index + 1) * Studio::barsInBlock));
    return { left, header + part * height, right - left, height };
}

void SongView::refresh()
{
    if (const auto now = studio.engine.currentBar().number; std::exchange (bar, now) != now)
        repaint();
}

void SongView::paint (juce::Graphics& g)
{
    const auto& song = studio.settings().song;
    const auto phrases = house::phrasesOf (song);
    for (int p = 0; p < house::numPhrases;)
    {
        // Neighbours of the same kind are one phrase on the screen.
        auto end = p + 1;
        const auto phrase = phrases[static_cast<std::size_t> (p)];
        while (end < house::numPhrases && phrases[static_cast<std::size_t> (end)] == phrase)
            ++end;
        const auto area = juce::Rectangle<float>::leftTopRightBottom (xOf (p * house::barsInPhrase), 0.0f, xOf (end * house::barsInPhrase) - 2.0f, static_cast<float> (header) - 4.0f);
        const auto look = parts::lookOf (phrase);
        g.setColour (phrase == house::Phrase::none ? juce::Colours::white.withAlpha (0.06f) : look.colour);
        g.fillRoundedRectangle (area, 2.0f);
        g.setColour (ink);
        g.setFont (font (16.0f));
        g.drawText (look.name, area, juce::Justification::centred, false);
        p = end;
    }

    for (int part = 0; part < house::numParts; ++part)
    {
        const auto& look = parts::of (static_cast<house::Part> (part));
        const auto row = block (part, 0);
        g.setColour (look.light);
        g.setFont (font (18.0f));
        g.drawText (look.name, row.withX (0).withWidth (names - 6), juce::Justification::centredLeft, false);
        const auto& bars = song[static_cast<std::size_t> (part)];
        for (int i = 0; i < numBlocks; ++i)
        {
            const auto area = block (part, i).toFloat().reduced (0.0f, 1.5f).withTrimmedRight (2.0f);
            g.setColour (juce::Colours::white.withAlpha (i / 2 % 2 == 0 ? 0.09f : 0.06f));
            g.fillRoundedRectangle (area, 2.0f);
        }
        for (int b = 0; b < house::numBars; ++b)
        {
            const auto loop = bars[static_cast<std::size_t> (b)];
            if (loop < 0)
                continue;
            const auto gap = b % Studio::barsInBlock == Studio::barsInBlock - 1 ? 2.0f : 0.0f;
            const auto area = juce::Rectangle<float>::leftTopRightBottom (xOf (b), static_cast<float> (row.getY()) + 1.5f, xOf (b + 1) - gap, static_cast<float> (row.getBottom()) - 1.5f);
            g.setColour (b % 2 == 0 ? look.light : look.light.darker (0.12f));
            g.fillRect (area);
        }
        g.setColour (ink);
        g.setFont (font (17.0f));
        for (int b = 0; b < house::numBars; ++b)
            if (const auto loop = bars[static_cast<std::size_t> (b)]; loop >= 0 && (b == 0 || bars[static_cast<std::size_t> (b - 1)] != loop))
                g.drawText (juce::String (loop + 1), juce::Rectangle<float> (xOf (b) + 5.0f, static_cast<float> (row.getY()), 18.0f, static_cast<float> (row.getHeight())), juce::Justification::centredLeft, false);
    }

    const auto x = xOf (bar);
    g.setColour (studio.isRecording() ? juce::Colour (0xffff3d24) : juce::Colours::white);
    g.fillRect (x - 1.0f, 0.0f, 2.5f, static_cast<float> (getHeight()));
}

void SongView::mouseDown (const juce::MouseEvent& e)
{
    lane = last = -1;
    if (studio.isRecording() || e.x < names)
        return;
    if (e.y < header)
    {
        const auto chosen = (e.x - names) * numBlocks / (getWidth() - names);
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
    const auto index = juce::jlimit (0, numBlocks - 1, juce::roundToInt (std::floor (static_cast<float> ((p.x - names) * numBlocks) / static_cast<float> (getWidth() - names))));
    if (index == last)
        return;
    const auto from = last < 0 ? index : last;
    for (int i = juce::jmin (from, index); i <= juce::jmax (from, index); ++i)
        studio.setBlock (static_cast<house::Part> (lane), i, painting);
    last = index;
    repaint();
}
