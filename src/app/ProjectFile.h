#pragma once

#include "engine/Project.h"

#include <juce_audio_formats/juce_audio_formats.h>

/** Saved projects: a zip with the settings as JSON and the user's own sounds as WAV files, so that one file has everything. */
namespace projectfile
{
const juce::String extension { ".jaquitas" };

/** The file that was there before is only replaced once the new one is complete. */
juce::Result save (const house::Project&, const juce::File&);

/** Leaves the project alone if the file can't be used. */
juce::Result load (house::Project&, const juce::File&);

/** Reads a WAV, AIFF, MP3 or other sound, up to longestSample seconds of it. */
constexpr double longestSample = 20.0;
juce::Result loadSample (house::SamplePtr&, const juce::File&);
} // namespace projectfile
