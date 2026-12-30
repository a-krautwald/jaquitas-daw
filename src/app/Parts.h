#pragma once

#include "Look.h"
#include "engine/Project.h"

/** What the four parts are called, and which light is theirs. */
namespace parts
{
struct Part
{
    const char* name;
    juce::Colour light;
};

const std::array<Part, house::numParts> all { { { "Drums", juce::Colour (0xffff6a2b) }, { "Bass", juce::Colour (0xff27b9f2) }, { "Lead", juce::Colour (0xffffc42e) }, { "Sampler", juce::Colour (0xffff4f8b) } } };
inline const Part& of (house::Part p) { return all[static_cast<std::size_t> (p)]; }

/** The machine that makes the sound, each after a kind that was used for the first house records. */
struct Machine
{
    const char *model, *kind;
    juce::Colour top, bottom, lettering, trim; // the body, what's printed on it, and its stripe
    look::Knob knob;
    std::array<juce::Colour, 4> keys; // the steps, one colour for each beat
    juce::Colour lamp;
    bool hasWood = false;
};
/** The drum machine changes its looks along with its kit. */
const Machine& machineOf (house::Part, int kit);

struct Knob
{
    const char* name;
    juce::String help;
    std::function<float& (house::Settings&)> value;
    bool isPitch = false; // shown in semitones
};
/** The knobs of a machine. */
std::vector<Knob> knobsOf (house::Part);
/** The strip of the mixer, from the top. */
std::vector<Knob> mixerOf (house::Part);
Knob levelOf (house::Part);

struct PhraseLook
{
    const char* name;
    juce::Colour colour;
};
PhraseLook lookOf (house::Phrase);

/** Which steps are used in each row of a loop, with the first step in the lowest bit and the top row first. */
using Picture = std::array<std::uint16_t, house::numNotes>;
Picture pictureOf (const house::Settings&, house::Part, int loop);
/** Rows and columns of dots, for a pad. */
void draw (juce::Graphics&, const Picture&, int numRows, juce::Rectangle<float>, juce::Colour);
} // namespace parts
