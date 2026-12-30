#pragma once

#include "Look.h"
#include "engine/Project.h"

/** What the four parts are called, and how each of them looks. */
namespace parts
{
struct Part
{
    const char* name;
    std::array<const char*, house::numLoops> loops;
    juce::Colour light, top, bottom, lettering;
};

const std::array<Part, house::numParts> all { {
    { "Drums", { "Classic", "Shuffle", "Stripped", "Peak" }, juce::Colour (0xffff6a2b), juce::Colour (0xffefe9da), juce::Colour (0xffd9d1bd), look::ink },
    { "Bass", { "Offbeat", "Rolling", "Deep", "Busy" }, juce::Colour (0xff35c3e8), juce::Colour (0xffdfe3e6), juce::Colour (0xffb3babf), look::ink },
    { "Lead", { "Stabs", "Chicago", "Long", "Lively" }, juce::Colour (0xffffc933), juce::Colour (0xff28497e), juce::Colour (0xff1b3460), juce::Colour (0xfff3f6ff) },
    { "Sampler", { "Once", "Answer", "Bounce", "Build" }, juce::Colour (0xffff5f93), juce::Colour (0xffc7bfb6), juce::Colour (0xffa39a90), look::ink },
} };

inline const Part& of (house::Part p) { return all[static_cast<std::size_t> (p)]; }

struct Knob
{
    const char* name;
    const char* help;
    std::function<float& (house::Settings&)> value;
};
/** The knobs of a machine. The first two are the ones to try first. */
std::vector<Knob> knobsOf (house::Part);
/** The strip of the mixer. */
std::vector<Knob> mixerOf (house::Part);
Knob levelOf (house::Part);

struct PhraseLook
{
    const char* name;
    juce::Colour colour;
};
PhraseLook lookOf (house::Phrase);
} // namespace parts
