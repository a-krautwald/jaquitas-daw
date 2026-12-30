#pragma once

#include "Project.h"

namespace house
{
/** Generates one drum of a 707, 808 or 909 in code. These are made from scratch, with no recordings of the machines in them. */
SamplePtr makeDrum (Kit, Drum);

/** What the drum is called on that machine. Only the percussion differs. */
const char* nameOf (Kit, Drum);

/** Someone singing a short "ah", for the sampler to start with. Generated too. */
SamplePtr makeVoice();
} // namespace house
