#pragma once

#include "Project.h"

#include <functional>

/** Finds the beats of a song, and cuts loops out of it. Not for the audio thread. */
namespace house
{
struct Beats
{
    std::vector<double> at; // where they are, in samples, from the first to the last
    int firstOfBar = 0;     // which of the first four begins a bar
    bool isSteady = true;   // the same tempo from start to end, as in anything made with a computer

    /** The tempo between two of the beats. */
    double bpm (double rate, std::size_t from, std::size_t to) const;
    double bpm (double rate) const { return at.size() < 2 ? 0.0 : bpm (rate, 0, at.size() - 1); }

    /** For when it was heard at twice or half the tempo. The beat at the index stays one. */
    void halve (std::size_t keep);
    void divide();
    /** Moves all of them, and leaves out what isn't in the song any more. */
    void move (double samples, double length);
};

/** Tells how far it is, from 0 to 1. Returning false stops it. */
using Working = std::function<bool (float)>;

/** Empty if the sound is too short to have any, or it was stopped. */
Beats findBeats (const Sample&, const Working& = {});

/** A loop from one beat to another, that follows the tempo of the project. A little of what's around it comes along for the crossfades. */
SamplePtr cutLoop (const Sample& song, const std::vector<double>& beats, std::size_t from, std::size_t count);
/** A piece of a sound, from one sample to another, that plays as it is. */
SamplePtr cutSound (const Sample& song, double from, double to);

/** Makes a sound into a loop, given where its beats are. False if they make no sense. */
bool makeLoop (Sample&, std::vector<double> beats);
} // namespace house
