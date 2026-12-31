#include "Parts.h"

namespace parts
{
using house::Settings;

const Machine& machineOf (house::Part part, int kit)
{
    using C = juce::Colour;
    static const std::array<Machine, house::numKits> drums { {
        { "R-707", "Rhythm machine", C (0xffa9aca9), C (0xff8b8e8c), C (0xff17191a), C (0xffe8622a),
          { C (0xff202224), C (0xff3a3d40), C (0xffffffff), C (0xff26292b) }, { C (0xff45494d), C (0xff63686d), C (0xff45494d), C (0xff63686d) }, C (0xffff5a1f) },
        { "R-808", "Rhythm machine", C (0xff34312e), C (0xff1f1d1b), C (0xffefe3c8), C (0xffe8742a),
          { C (0xff111111), C (0xff2a2826), C (0xffffffff), C (0xffd9b46a) }, { C (0xff8e2418), C (0xffa3561a), C (0xffa58a24), C (0xff9c978b) }, C (0xffffd98a) },
        { "R-909", "Rhythm machine", C (0xffe1dfd8), C (0xffc4c1b8), C (0xff2b2c2e), C (0xffe8642a),
          { C (0xff3a3c3f), C (0xff595c60), C (0xffffffff), C (0xff5a5c5e) }, { C (0xfff1efe8), C (0xffb5b4af), C (0xfff1efe8), C (0xffb5b4af) }, C (0xffff3b22) },
    } };
    static const Machine bass { "B-303", "Bass line", C (0xffd3d6d9), C (0xffa6aaae), C (0xff1c1e20), C (0xff1287b8),
                                { C (0xff16181a), C (0xff303337), C (0xffffffff), C (0xff3f4346) }, { C (0xffeceff1), C (0xffb9bec2), C (0xffeceff1), C (0xffb9bec2) }, C (0xff17a8e6) };
    static const Machine lead { "J-106", "Polyphonic synthesiser", C (0xff2b2d33), C (0xff1a1b1f), C (0xffeceef0), C (0xffd2452f),
                                { C (0xff0f1012), C (0xffb9bec4), C (0xff17181a), C (0xff9da3aa), true }, { C (0xff5b6068), C (0xff3f434a), C (0xff5b6068), C (0xff3f434a) }, C (0xffffb81f), true };
    static const Machine sampler { "S-1200", "Sampling station", C (0xffcac3b2), C (0xffa79f8d), C (0xff25262b), C (0xffc02f52),
                                   { C (0xff2b2f38), C (0xff4a505d), C (0xffffffff), C (0xff55524a) }, { C (0xff565c69), C (0xff7b818d), C (0xff565c69), C (0xff7b818d) }, C (0xffff3f7d) };
    switch (part)
    {
        case house::bassPart:    return bass;
        case house::leadPart:    return lead;
        case house::samplerPart: return sampler;
        case house::drumPart:
        case house::numParts: break;
    }
    return drums[static_cast<std::size_t> (juce::jlimit (0, house::numKits - 1, kit))];
}

std::vector<Knob> knobsOf (house::Part part)
{
    const auto echo = Knob { "Echo", "Repeats that follow the tempo", [part] (Settings& s) -> float& { return s.channels[static_cast<std::size_t> (part)].echo; } };
    const auto room = Knob { "Room", "How far away it sounds", [part] (Settings& s) -> float& { return s.channels[static_cast<std::size_t> (part)].room; } };
    switch (part)
    {
        case house::bassPart:
            return { { "Brightness", "Dark to the left, bright to the right", [] (Settings& s) -> float& { return s.bass.brightness; } },
                     { "Squelch", "Makes it whistle and squelch. Turn it up with Bite", [] (Settings& s) -> float& { return s.bass.squelch; } },
                     { "Bite", "How much every note opens up", [] (Settings& s) -> float& { return s.bass.bite; } },
                     { "Length", "Short and tight, or long", [] (Settings& s) -> float& { return s.bass.length; } }, echo, room };
        case house::leadPart:
            return { { "Brightness", "Dark to the left, bright to the right", [] (Settings& s) -> float& { return s.lead.tone; } },
                     { "Length", "Short stabs, or long chords", [] (Settings& s) -> float& { return s.lead.length; } }, echo, room };
        case house::samplerPart:
            return { { "Pitch", "An octave down to an octave up", [] (Settings& s) -> float& { return s.sampler.pitch; }, true },
                     { "Length", "Cuts the sound shorter. A loop fades after every lit step", [] (Settings& s) -> float& { return s.sampler.length; } },
                     { "Start", "Skips the beginning of the sound. A loop starts from another step, and stays in time", [] (Settings& s) -> float& { return s.sampler.start; } }, echo, room };
        case house::drumPart:
        case house::numParts: break;
    }
    return { { "Pitch", "The whole kit, an octave down to an octave up. Each drum has its own knob as well", [] (Settings& s) -> float& { return s.drumPitch; }, true },
             { "Swing", "Straight to the left, more shuffle to the right. It goes for every part", [] (Settings& s) -> float& { return s.swing; } }, echo, room };
}

std::vector<Knob> mixerOf (house::Part part)
{
    const auto p = static_cast<std::size_t> (part);
    return { { "High", "The treble. All the way down takes it out", [p] (Settings& s) -> float& { return s.channels[p].high; } },
             { "Mid", "The middle. All the way down takes it out", [p] (Settings& s) -> float& { return s.channels[p].mid; } },
             { "Low", "The bottom. All the way down takes it out", [p] (Settings& s) -> float& { return s.channels[p].low; } },
             { "Filter", "Left takes the top away, right takes the bottom away. Double-click for the middle", [p] (Settings& s) -> float& { return s.channels[p].filter; } } };
}

Knob levelOf (house::Part part)
{
    return { "Volume", "How loud it is in the mix", [p = static_cast<std::size_t> (part)] (Settings& s) -> float& { return s.channels[p].level; } };
}

PhraseLook lookOf (house::Phrase phrase)
{
    switch (phrase)
    {
        case house::Phrase::intro:  return { "Intro", juce::Colour (0xff6f9dff) };
        case house::Phrase::up:     return { "Up", juce::Colour (0xffd9b13a) };
        case house::Phrase::chorus: return { "Chorus", juce::Colour (0xffe8573a) };
        case house::Phrase::down:   return { "Down", juce::Colour (0xff36b79b) };
        case house::Phrase::outro:  return { "Outro", juce::Colour (0xff6f9dff) };
        case house::Phrase::none:   break;
    }
    return { "", juce::Colours::transparentBlack };
}

//==============================================================================
Picture pictureOf (const Settings& s, house::Part part, int loop)
{
    Picture picture {};
    const auto l = static_cast<std::size_t> (loop);
    for (std::size_t step = 0; step < house::numSteps; ++step)
    {
        const auto bit = static_cast<std::uint16_t> (1u << step);
        if (part == house::drumPart)
        {
            for (std::size_t drum = 0; drum < house::numDrums; ++drum)
                if (s.drumLoops[l].hits[drum][step] != house::Hit::off)
                    picture[drum] = static_cast<std::uint16_t> (picture[drum] | bit);
        }
        else if (const auto note = s.noteLoops[static_cast<std::size_t> (part)][l][step].note; note >= 0 && note < house::numNotes)
        {
            auto& row = picture[static_cast<std::size_t> (house::numNotes - 1 - note)];
            row = static_cast<std::uint16_t> (row | bit);
        }
    }
    return picture;
}

void draw (juce::Graphics& g, const Picture& picture, int numRows, juce::Rectangle<float> area, juce::Colour colour)
{
    const auto w = area.getWidth() / house::numSteps, h = area.getHeight() / static_cast<float> (numRows);
    juce::RectangleList<float> unlit, lit;
    for (int row = 0; row < numRows; ++row)
        for (int step = 0; step < house::numSteps; ++step)
            ((picture[static_cast<std::size_t> (row)] >> step & 1) != 0 ? lit : unlit)
                .addWithoutMerging ({ area.getX() + w * static_cast<float> (step), area.getY() + h * static_cast<float> (row), w * (step % 4 == 3 ? 0.62f : 0.78f), h * 0.72f });
    g.setColour (colour.withMultipliedAlpha (0.14f));
    g.fillRectList (unlit);
    g.setColour (colour);
    g.fillRectList (lit);
}
} // namespace parts
