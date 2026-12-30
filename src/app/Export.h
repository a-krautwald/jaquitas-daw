#pragma once

#include "engine/Project.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace exporting
{
constexpr double sampleRate = 44100.0; // what rekordbox, CDs and most shops use
constexpr int bitsPerSample = 24;

constexpr int wholeTrack = 0;

/** Told how far it is, from 0 to 1. Returning false stops it. */
using Progress = std::function<bool (float)>;

/** Writes the whole track to a WAV, or the loops that are chosen now for a number of bars. Then it goes on until the last sound has died away.
    The first beat is on the very first sample. */
juce::Result toWav (const house::Project&, int barsOrWholeTrack, const juce::File&, const Progress& = {});

/** The name of the project with today's date, and _rev2 and so on for later ones the same day. */
juce::File nextFile (const juce::File& folder, const juce::String& projectName, juce::Time now = juce::Time::getCurrentTime());
} // namespace exporting
