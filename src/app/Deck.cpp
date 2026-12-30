#include "Deck.h"

using namespace look;

Deck::Deck (Studio& s)
    : jog (s), modes ({ "Loops", "Track" }, amber), cue ("Cue", RoundButton::Sign::cue, amber), play ("Play", RoundButton::Sign::play, go), studio (s),
      backdrop ([this] (juce::Graphics& g)
      {
          const auto r = getLocalBounds();
          drawPlate (g, r.toFloat().withTrimmedBottom (8.0f), juce::Colour (0xff2d2f33), juce::Colour (0xff1d1f22), 7.0f);
          g.setColour (faint);
          g.setFont (font (14.0f).withExtraKerningFactor (0.08f));
          g.drawText ("WHAT PLAYS", modes.getBounds().translated (0, -20).withHeight (18).expanded (6, 0), juce::Justification::centred, false);
          g.drawText ("TO START", cue.getBounds().translated (0, cue.getHeight() - 2).withHeight (16), juce::Justification::centred, false);
          g.drawText ("PLAY / STOP", play.getBounds().translated (0, play.getHeight() - 2).withHeight (16), juce::Justification::centred, false);
      })
{
    modes.onChoose = [this] (int mode) { studio.setPlaysTrack (mode == 1); };
    modes.buttons[0]->setTooltip ("Play repeats the loops that are chosen on the pads");
    modes.buttons[1]->setTooltip ("Play goes through the track on the display above");
    record.setTooltip ("Play with the pads, and it's written into the track");
    record.setColour (juce::TextButton::buttonOnColourId, hot);
    record.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    record.setMouseClickGrabsKeyboardFocus (false);
    record.onClick = [this] { onRecord(); };
    cue.setTooltip ("Back to the start of the track (Home)");
    cue.onClick = [this] { studio.cue(); };
    play.setTooltip ("Start or stop (space bar)");
    play.onClick = [this] { onPlay(); };
    for (auto* c : std::initializer_list<juce::Component*> { &backdrop, &jog, &modes, &record, &cue, &play })
        addAndMakeVisible (c);
}

void Deck::refresh()
{
    jog.refresh();
    modes.choose (studio.playsTrack() || studio.isRecording() ? 1 : 0);
    record.setToggleState (studio.isRecording(), juce::dontSendNotification);
    record.setButtonText (studio.isRecording() ? "Stop recording" : "Record");
    play.setToggleState (studio.engine.isPlaying(), juce::dontSendNotification);
}

void Deck::resized()
{
    backdrop.setBounds (getLocalBounds());
    auto r = getLocalBounds().withTrimmedBottom (8).reduced (10, 8);
    jog.setBounds (r.removeFromTop (r.getWidth()));
    r.removeFromTop (42);
    modes.setBounds (r.removeFromTop (46));
    r.removeFromTop (12);
    record.setBounds (r.removeFromTop (46));
    auto rounds = r.removeFromBottom (128).withTrimmedBottom (18);
    cue.setBounds (rounds.removeFromLeft (rounds.getWidth() / 2));
    play.setBounds (rounds);
}
