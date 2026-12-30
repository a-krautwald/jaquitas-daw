#pragma once

#include "engine/Project.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace exporting
{
constexpr double sampleRate = 44100.0; // what rekordbox, CDs and most shops use
constexpr int bitsPerSample = 24;

/** Writes the whole track to a WAV, or the loops that are chosen now for a number of bars. Then it goes on until the last sound has died away.
    The first beat is on the very first sample. */
constexpr int wholeTrack = 0;
juce::Result toWav (const house::Project&, int barsOrWholeTrack, const juce::File&);

/** The name of the project with today's date, and _rev2 and so on for later ones the same day. */
juce::File nextFile (const juce::File& folder, const juce::String& projectName, juce::Time now = juce::Time::getCurrentTime());
} // namespace exporting
