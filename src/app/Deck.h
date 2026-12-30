#pragma once

#include "Controls.h"

/** What's under the left hand on a DJ controller: jog wheel, Cue and Play. It's there whatever else is open. */
class Deck final : public juce::Component
{
public:
    explicit Deck (Studio&);
    void refresh();
    void resized() override;

    JogWheel jog;
    Switch modes;
    juce::TextButton record { "Record" };
    RoundButton cue, play;
    /** So that whoever has the display can say something about it. */
    std::function<void()> onPlay, onRecord;

private:
    Studio& studio;
    look::Backdrop backdrop;
};
