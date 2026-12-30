#include "Parts.h"

namespace parts
{
using house::Settings;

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
            return { { "Pitch", "An octave down to an octave up", [] (Settings& s) -> float& { return s.sampler.pitch; } },
                     { "Length", "Cuts the sound shorter", [] (Settings& s) -> float& { return s.sampler.length; } },
                     { "Start", "Skips the beginning of the sound", [] (Settings& s) -> float& { return s.sampler.start; } }, echo, room };
        case house::drumPart:
        case house::numParts: break;
    }
    return { echo, room };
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
        case house::Phrase::intro:  return { "Intro", juce::Colour (0xff8fb8ff) };
        case house::Phrase::up:     return { "Up", juce::Colour (0xffffd45e) };
        case house::Phrase::chorus: return { "Chorus", juce::Colour (0xffff8a5c) };
        case house::Phrase::down:   return { "Down", juce::Colour (0xff7fd6c2) };
        case house::Phrase::outro:  return { "Outro", juce::Colour (0xff8fb8ff) };
        case house::Phrase::none:   break;
    }
    return { "", juce::Colours::transparentBlack };
}
} // namespace parts
