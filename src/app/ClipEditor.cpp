#include "ClipEditor.h"

#include "ProjectFile.h"

using namespace look;

namespace
{
using Area = juce::Rectangle<float>;
constexpr std::size_t mostBeats = house::maxClipBars * house::beatsInBar;
constexpr double beatsShown = 32.0;
const juce::Colour light { 0xffff4f8b };

juce::String timeOf (double seconds)
{
    const auto s = static_cast<int> (seconds);
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

const parts::Machine& machine() { return parts::machineOf (house::samplerPart, 0); }
} // namespace

/** Everything that takes a while. */
class ClipEditor::Loader final : private juce::Thread
{
public:
    Loader (juce::File f, bool shouldFindBeats) : Thread ("Song"), file (std::move (f)), findsBeats (shouldFindBeats) { startThread(); }
    ~Loader() override { stopThread (-1); } // it looks whether it should stop all the time

    std::atomic<bool> finished { false };
    std::atomic<float> progress { 0.0f };

    // Only once it's finished
    juce::Result result = juce::Result::ok();
    house::SamplePtr song;
    house::Beats beats;
    Picture picture;

private:
    void run() override
    {
        const auto working = [this] (float from, float size)
        {
            return [this, from, size] (float p)
            {
                progress = from + size * p;
                return ! threadShouldExit();
            };
        };
        try
        {
            result = projectfile::loadSong (song, file, working (0.0f, findsBeats ? 0.6f : 0.9f));
            if (result.wasOk() && findsBeats)
                beats = house::findBeats (*song, working (0.6f, 0.35f));
            if (result.wasOk() && ! threadShouldExit())
                draw();
        }
        catch (const std::bad_alloc&)
        {
            song = nullptr;
            result = juce::Result::fail ("There isn't enough memory for " + file.getFileName() + ".");
        }
        finished = true;
    }

    void draw()
    {
        const auto size = song->left.size();
        picture.dots.assign (size / Picture::samplesPerDot + 1, {});
        const auto isMono = song->right.empty();
        const auto lowPass = static_cast<float> (1.0 - std::exp (-2.0 * house::pi * 180.0 / song->rate)), highPass = static_cast<float> (1.0 - std::exp (-2.0 * house::pi * 2500.0 / song->rate));
        auto low = 0.0f, lower = 0.0f, middle = 0.0f, loudest = 0.05f;
        for (std::size_t i = 0; i < size; ++i)
        {
            const auto x = isMono ? song->left[i] : 0.5f * (song->left[i] + song->right[i]);
            low += lowPass * (x - low);
            lower += lowPass * (low - lower);
            middle += highPass * (x - middle);
            auto& dot = picture.dots[i / Picture::samplesPerDot];
            dot = { juce::jmax (dot[0], std::abs (lower)), juce::jmax (dot[1], std::abs (middle - lower)), juce::jmax (dot[2], std::abs (x - middle)) };
            loudest = juce::jmax (loudest, std::abs (x));
        }
        for (auto& dot : picture.dots)
            for (auto& band : dot)
                band = juce::jmin (1.0f, band / loudest);
    }

    const juce::File file;
    const bool findsBeats;
};

//==============================================================================
ClipEditor::ClipEditor (Studio& s, const juce::File& f, std::optional<Choice> before)
    : file (f), kinds ({ "Loop", "One sound" }, light), bars ({ "1 bar", "2 bars", "3 bars", "4 bars" }, light), studio (s),
      backdrop ([this] (juce::Graphics& g) { paintBackdrop (g); }), loader (std::make_unique<Loader> (f, ! before))
{
    if (before)
        picked = *before;
    kinds.onChoose = [this] (int kind) { setLoops (kind == 0); };
    bars.onChoose = [this] (int chosen) { pick (picked.first, static_cast<std::size_t> ((chosen + 1) * house::beatsInBar)); };
    earlier.setTooltip ("One beat earlier");
    later.setTooltip ("One beat later");
    earlier.onClick = [this] { if (picked.first > 0) pick (picked.first - 1, picked.count); };
    later.onClick = [this] { if (picked.first + 1 + picked.count < picked.beats.at.size()) pick (picked.first + 1, picked.count); };
    halve.setTooltip ("For when there are two lines to every beat");
    divide.setTooltip ("For when there's a line to every other beat");
    offbeat.setTooltip ("For when the lines are in between the beats");
    nudgeBack.setTooltip ("Moves the lines back a little");
    nudgeOn.setTooltip ("Moves the lines on a little");
    halve.onClick = [this] { changeBeats ([this] (house::Beats& b) { b.halve (picked.first); }); };
    divide.onClick = [this] { changeBeats ([] (house::Beats& b) { b.divide(); }); };
    offbeat.onClick = [this] { changeBeats ([this] (house::Beats& b) { b.move (0.5 * (b.at[picked.first + 1] - b.at[picked.first]), songLength()); }); };
    nudgeBack.onClick = [this] { changeBeats ([this] (house::Beats& b) { b.move (-0.003 * song->rate, songLength()); }); };
    nudgeOn.onClick = [this] { changeBeats ([this] (house::Beats& b) { b.move (0.003 * song->rate, songLength()); }); };
    nudgeBack.setRepeatSpeed (400, 90);
    nudgeOn.setRepeatSpeed (400, 90);
    listenButton.setTooltip ("Plays what's picked, round and round at the tempo of your track. Press Play as well to hear them together");
    listenButton.setColour (juce::TextButton::buttonOnColourId, go);
    listenButton.onClick = [this] { listen (! isListening); };
    cancel.setTooltip ("Esc");
    cancel.onClick = [this] { if (onCancel) onCancel(); };
    useButton.setColour (juce::TextButton::buttonColourId, amber);
    useButton.setColour (juce::TextButton::textColourOffId, ink);
    useButton.onClick = [this] { use(); };
    whole.setTooltip ("The whole song. Click to go there");
    close.setTooltip ("Click where the loop should begin, or drag across the beats you want");

    addAndMakeVisible (backdrop);
    for (auto* c : std::initializer_list<juce::Component*> { &whole, &close, &kinds, &bars, &earlier, &later, &halve, &divide, &offbeat, &nudgeBack, &nudgeOn, &listenButton, &cancel, &useButton })
        addAndMakeVisible (c);
    for (auto* c : getChildren())
    {
        c->setMouseClickGrabsKeyboardFocus (false);
        c->setEnabled (c == &cancel || c == &backdrop);
    }
}

ClipEditor::~ClipEditor() { studio.engine.preview (nullptr); }

void ClipEditor::started()
{
    const auto isBack = picked.count > 0;
    if (! isBack)
    {
        picked.beats = std::move (loader->beats);
        const auto& beats = picked.beats.at;
        picked.isLoop = beats.size() > house::beatsInBar && songLength() > 1.5 * song->rate;
        picked.to = juce::jmin (songLength(), projectfile::longestSample * song->rate);
        if (beats.size() > 1)
        {
            // The first bar that's about as loud as the song gets
            const auto loudnessOf = [this, &beats] (std::size_t first)
            {
                auto sum = 0.0;
                const auto to = static_cast<std::size_t> (beats[juce::jmin (first + 4, beats.size() - 1)]);
                auto i = static_cast<std::size_t> (beats[first]);
                const auto size = static_cast<double> (juce::jmax<std::size_t> (1, to - i));
                for (; i < juce::jmin (to, song->left.size()); ++i)
                    sum += static_cast<double> (song->left[i] * song->left[i]);
                return sum / size;
            };
            std::vector<double> loud;
            const auto begin = static_cast<std::size_t> (picked.beats.firstOfBar);
            for (auto b = begin; b + 4 < beats.size(); b += 4)
                loud.push_back (loudnessOf (b));
            const auto most = loud.empty() ? 0.0 : *std::max_element (loud.begin(), loud.end());
            const auto found = std::find_if (loud.begin(), loud.end(), [most] (double x) { return x >= 0.6 * most; });
            picked.first = loud.empty() ? 0 : begin + 4 * static_cast<std::size_t> (found - loud.begin());
            picked.count = juce::jmin (beats.size() <= mostBeats + 1 ? mostBeats : mostBeats / 2, beats.size() - 1 - picked.first);
        }
    }
    const auto hasBeats = picked.beats.at.size() > 1;
    for (auto* c : getChildren())
        c->setEnabled (true);
    kinds.buttons[0]->setEnabled (hasBeats);
    if (hasBeats)
        viewLength = juce::jmin (songLength(), beatsShown * 60.0 * song->rate / picked.beats.bpm (song->rate));
    if (! picked.isLoop)
        viewLength = juce::jmin (songLength(), 1.25 * picked.to);
    viewStart = 0.0;
    show (pickedFrom(), pickedTo());
    changed();
}

void ClipEditor::refresh()
{
    if (loader != nullptr)
    {
        if (loader->finished)
        {
            const auto result = loader->result;
            song = loader->song;
            picture = std::move (loader->picture);
            if (result.wasOk())
                started();
            loader.reset();
            if (result.failed())
            {
                song = nullptr;
                if (onProblem)
                    juce::MessageManager::callAsync ([call = onProblem, text = result.getErrorMessage()] { call (text); }); // it closes this
            }
        }
        else if (const auto p = loader->progress.load(); p - progress > 0.01f)
        {
            progress = p;
            close.repaint();
        }
        return;
    }
    if (song == nullptr)
        return;
    if (const auto p = isListening ? studio.engine.previewPlace() : -1.0f; ! juce::exactlyEqual (std::exchange (place, p), p))
        close.repaint();
    if (const auto bpm = studio.settings().bpm; ! juce::exactlyEqual (std::exchange (tempo, bpm), bpm))
        repaint (titleArea());
}

//==============================================================================
house::SamplePtr ClipEditor::cut() const
{
    if (song == nullptr)
        return nullptr;
    return picked.isLoop ? house::cutLoop (*song, picked.beats.at, picked.first, picked.count) : house::cutSound (*song, picked.from, picked.to);
}

void ClipEditor::use()
{
    if (const auto clip = isUsed ? nullptr : cut(); clip != nullptr && onUse)
    {
        isUsed = true; // a double click is one click
        onUse (clip);
    }
}

void ClipEditor::listen (bool shouldPlay)
{
    isListening = shouldPlay && song != nullptr;
    listenButton.setToggleState (isListening, juce::dontSendNotification);
    listenButton.setButtonText (isListening ? "Stop" : "Listen");
    studio.engine.preview (isListening ? cut() : nullptr);
}

void ClipEditor::pick (std::size_t first, std::size_t count)
{
    const auto last = picked.beats.at.size() - 1;
    picked.first = juce::jmin (first, last - 1);
    picked.count = juce::jlimit<std::size_t> (1, juce::jmin (mostBeats, last - picked.first), count);
    show (pickedFrom(), pickedTo());
    changed();
}

void ClipEditor::pickSound (double from, double to)
{
    const auto shortest = 0.02 * song->rate;
    picked.from = juce::jlimit (0.0, juce::jmax (0.0, songLength() - shortest), from);
    picked.to = juce::jlimit (juce::jmin (songLength(), picked.from + shortest), juce::jmin (songLength(), picked.from + projectfile::longestSample * song->rate), to);
    changed();
}

void ClipEditor::setLoops (bool shouldLoop)
{
    if (song == nullptr || (shouldLoop && picked.beats.at.size() < 2) || shouldLoop == picked.isLoop)
        return;
    // The same piece of the song, as near as it gets
    if (shouldLoop)
    {
        picked.first = juce::jmin (beatAt (picked.from + 0.05 * song->rate), picked.beats.at.size() - 2);
        picked.count = juce::jmin (juce::jmax<std::size_t> (1, picked.count), picked.beats.at.size() - 1 - picked.first);
    }
    else
    {
        picked.from = pickedFrom();
        picked.to = pickedTo();
    }
    picked.isLoop = shouldLoop;
    show (pickedFrom(), pickedTo());
    changed();
}

void ClipEditor::jumpTo (double sample)
{
    if (picked.isLoop)
    {
        const auto step = static_cast<double> (house::beatsInBar), phase = static_cast<double> (picked.first % house::beatsInBar);
        const auto bar = juce::jmax (0.0, std::round ((static_cast<double> (beatAt (sample)) - phase) / step));
        auto first = static_cast<std::size_t> (bar * step + phase);
        while (first >= static_cast<std::size_t> (house::beatsInBar) && first + picked.count >= picked.beats.at.size())
            first -= house::beatsInBar;
        pick (first, picked.count);
    }
    else
    {
        const auto size = picked.to - picked.from;
        pickSound (juce::jmin (sample, songLength() - size), juce::jmin (sample, songLength() - size) + size);
        show (picked.from, picked.to);
    }
}

void ClipEditor::changeBeats (const std::function<void (house::Beats&)>& how)
{
    if (song == nullptr || ! picked.isLoop)
        return;
    // The loop stays where it is, as well as it can.
    const auto from = pickedFrom();
    auto beats = picked.beats;
    how (beats);
    // Too slow or too fast to be music, or too few to pick from
    const auto bpm = beats.bpm (song->rate);
    if (beats.at.size() < 2 || bpm < 30.0 || bpm > 400.0)
        return;
    const auto wasAll = picked.count;
    picked.beats = std::move (beats);
    const auto nearest = std::min_element (picked.beats.at.begin(), picked.beats.at.end() - 1, [from] (double a, double b) { return std::abs (a - from) < std::abs (b - from); });
    pick (static_cast<std::size_t> (nearest - picked.beats.at.begin()), wasAll);
}

std::size_t ClipEditor::beatAt (double sample) const
{
    const auto& at = picked.beats.at;
    const auto after = std::upper_bound (at.begin(), at.end(), sample);
    return after == at.begin() ? 0 : static_cast<std::size_t> (after - at.begin()) - 1;
}

/** Moves the picture only if this isn't in it. */
void ClipEditor::show (double from, double to)
{
    const auto margin = 0.06 * viewLength;
    if (from < viewStart || to > viewStart + viewLength)
        viewStart = from - margin;
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, songLength() - viewLength), viewStart);
}

void ClipEditor::changed (bool isDone)
{
    kinds.choose (picked.isLoop ? 0 : 1);
    bars.choose (picked.isLoop && picked.count % house::beatsInBar == 0 ? static_cast<int> (picked.count) / house::beatsInBar - 1 : -1);
    for (auto* c : std::initializer_list<juce::Component*> { &bars, &earlier, &later, &halve, &divide, &offbeat, &nudgeBack, &nudgeOn })
        c->setVisible (picked.isLoop);
    useButton.setButtonText (picked.isLoop ? "Use this loop" : "Use this sound");
    if (isListening && isDone)
        studio.engine.preview (cut());
    if (std::exchange (hasPaintedLoops, picked.isLoop) != picked.isLoop)
        backdrop.repaint();
    whole.repaint();
    close.repaint();
    repaint (titleArea());
}

juce::String ClipEditor::summary() const
{
    if (song == nullptr)
        return {};
    const auto when = timeOf (pickedFrom() / song->rate);
    if (! picked.isLoop)
        return juce::String ((picked.to - picked.from) / song->rate, 2) + " seconds, from " + when;
    const auto n = static_cast<int> (picked.count), whole4 = n / house::beatsInBar;
    const auto size = n % house::beatsInBar == 0 ? juce::String (whole4) + (whole4 == 1 ? " bar" : " bars") : juce::String (n) + (n == 1 ? " beat" : " beats");
    return size + " from " + when + ", " + juce::String (picked.beats.bpm (song->rate, picked.first, picked.first + picked.count), 1) + " BPM, played at " + juce::String (juce::roundToInt (studio.settings().bpm));
}

//==============================================================================
double ClipEditor::Wave::start() const { return isWhole ? 0.0 : editor.viewStart; }
double ClipEditor::Wave::length() const { return juce::jmax (1.0, isWhole ? editor.songLength() : editor.viewLength); }
float ClipEditor::Wave::xOf (double sample) const { return 4.0f + static_cast<float> ((sample - start()) / length()) * static_cast<float> (getWidth() - 8); }
double ClipEditor::Wave::sampleAt (float x) const { return start() + static_cast<double> ((x - 4.0f) / static_cast<float> (getWidth() - 8)) * length(); }

void ClipEditor::Wave::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    drawGlass (g, all, 3.0f);
    const auto r = all.reduced (4.0f, 3.0f);
    if (editor.song == nullptr)
    {
        if (isWhole)
            return;
        g.setColour (silk);
        g.setFont (font (20.0f));
        g.drawText (editor.progress < 0.6f ? "Loading the song" : "Looking for the beats", r.withTrimmedBottom (40.0f), juce::Justification::centred, false);
        const auto bar = Area (300.0f, 6.0f).withCentre (r.getCentre().translated (0.0f, 14.0f));
        g.setColour (light.withAlpha (0.2f));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (light);
        g.fillRoundedRectangle (bar.withWidth (juce::jmax (6.0f, editor.progress * bar.getWidth())), 3.0f);
        return;
    }
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (r.toNearestInt());

    const auto from = xOf (editor.pickedFrom()), to = xOf (editor.pickedTo());
    const auto selection = r.withLeft (from).withRight (juce::jmax (from + 2.0f, to));
    g.setColour (light.withAlpha (isWhole ? 0.35f : 0.20f));
    g.fillRect (selection);

    // The lows behind, then the middle and the highs on top of them
    const auto& dots = editor.picture.dots;
    const auto waveArea = isWhole ? r : r.withTrimmedTop (22.0f).withTrimmedBottom (6.0f);
    const std::array<juce::Colour, 3> colours { juce::Colour (0xff2f6bff), juce::Colour (0xffffa94d), juce::Colour (0xfff4f7fa) };
    std::array<juce::RectangleList<float>, 3> inside, outside;
    for (auto x = r.getX(); x < r.getRight(); x += 1.0f)
    {
        const auto first = sampleAt (x), last = sampleAt (x + 1.0f);
        if (first < 0.0 || first >= editor.songLength())
            continue;
        const auto a = static_cast<std::size_t> (first / static_cast<double> (Picture::samplesPerDot)), b = juce::jlimit (a + 1, juce::jmax (a + 1, dots.size()), static_cast<std::size_t> (last / static_cast<double> (Picture::samplesPerDot)) + 1);
        std::array<float, 3> peak {};
        for (auto i = a; i < juce::jmin (b, dots.size()); ++i)
            for (std::size_t band = 0; band < peak.size(); ++band)
                peak[band] = juce::jmax (peak[band], dots[i][band]);
        for (std::size_t band = 0; band < peak.size(); ++band)
            (x >= from && x <= to ? inside : outside)[band].addWithoutMerging (Area (1.0f, juce::jmax (1.0f, peak[band] * (band == 2 ? 0.8f : 1.0f) * waveArea.getHeight())).withCentre ({ x + 0.5f, waveArea.getCentreY() }));
    }
    for (std::size_t band = 0; band < colours.size(); ++band)
    {
        g.setColour (colours[band].withMultipliedBrightness (0.45f));
        g.fillRectList (outside[band]);
        g.setColour (colours[band]);
        g.fillRectList (inside[band]);
    }

    if (isWhole)
    {
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.drawRect (r.withLeft (xOf (editor.viewStart)).withRight (xOf (editor.viewStart + editor.viewLength)), 1.5f);
        return;
    }

    // A line for each beat. Bars are counted from the start of the loop, since that's its first beat.
    const auto& beats = editor.picked.beats.at;
    if (editor.picked.isLoop)
    {
        g.setFont (font (15.0f));
        for (auto i = editor.beatAt (start()); i < beats.size() && beats[i] <= start() + length(); ++i)
        {
            const auto x = xOf (beats[i]);
            const auto bar = i % house::beatsInBar == editor.picked.first % house::beatsInBar;
            const auto isIn = i >= editor.picked.first && i < editor.picked.first + editor.picked.count;
            g.setColour ((bar ? juce::Colours::white : silk).withAlpha (bar ? 0.85f : 0.38f));
            g.fillRect (Area (bar ? 2.0f : 1.0f, r.getHeight() - (bar ? 0.0f : 18.0f)).withPosition (x - (bar ? 1.0f : 0.5f), r.getY() + (bar ? 0.0f : 18.0f)));
            if (isIn)
            {
                const auto n = static_cast<int> (i - editor.picked.first);
                g.setColour (juce::Colours::white.withAlpha (bar ? 1.0f : 0.6f));
                g.drawText (bar ? juce::String (n / house::beatsInBar + 1) : juce::String (n / house::beatsInBar + 1) + "." + juce::String (n % house::beatsInBar + 1),
                            Area (x + 5.0f, r.getY(), 40.0f, 18.0f), juce::Justification::centredLeft, false);
            }
        }
    }

    // Handles to pull at either end
    for (const auto x : { from, to })
    {
        g.setColour (light);
        g.fillRect (Area (3.0f, r.getHeight()).withPosition (x - 1.5f, r.getY()));
        const auto grip = Area (13.0f, 34.0f).withCentre ({ x, r.getBottom() - 24.0f });
        g.fillRoundedRectangle (grip, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.9f));
        for (const auto dx : { -2.0f, 2.0f })
            g.fillRect (Area (1.4f, 16.0f).withCentre (grip.getCentre().translated (dx, 0.0f)));
    }
    if (editor.place >= 0.0f && editor.picked.isLoop)
    {
        const auto beat = editor.picked.first + juce::jmin (static_cast<std::size_t> (editor.place), editor.picked.count - 1);
        const auto at = beats[beat] + static_cast<double> (editor.place - std::floor (editor.place)) * (beats[beat + 1] - beats[beat]);
        g.setColour (go);
        g.fillRect (Area (2.5f, r.getHeight()).withPosition (xOf (at) - 1.2f, r.getY()));
    }
    drawReflection (g, all, 3.0f);
}

ClipEditor::Wave::Drag ClipEditor::Wave::handleAt (float x) const
{
    const auto toStart = std::abs (x - xOf (editor.pickedFrom())), toEnd = std::abs (x - xOf (editor.pickedTo()));
    if (juce::jmin (toStart, toEnd) > 9.0f)
        return Drag::nothing;
    return toStart < toEnd ? Drag::start : Drag::end;
}

void ClipEditor::Wave::mouseMove (const juce::MouseEvent& e)
{
    const auto isHandle = ! isWhole && editor.song != nullptr && handleAt (e.position.x) != Drag::nothing;
    setMouseCursor (isHandle ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void ClipEditor::Wave::mouseDown (const juce::MouseEvent& e)
{
    if (editor.song == nullptr)
        return;
    if (isWhole)
    {
        dragging = Drag::song;
        return drag (e.position.x);
    }
    dragging = handleAt (e.position.x);
    if (dragging != Drag::nothing)
        return;
    dragging = Drag::both;
    anchor = juce::jlimit (0.0, editor.songLength() - 1.0, sampleAt (e.position.x));
    auto& p = editor.picked;
    if (p.isLoop)
    {
        p.first = juce::jmin (editor.beatAt (anchor), p.beats.at.size() - 2);
        p.count = juce::jmin (p.count, p.beats.at.size() - 1 - p.first);
        editor.changed (false);
    }
    else
        editor.pickSound (anchor, anchor + p.to - p.from);
}

void ClipEditor::Wave::mouseDrag (const juce::MouseEvent& e)
{
    if (editor.song != nullptr && dragging != Drag::nothing)
        drag (e.position.x);
}

void ClipEditor::Wave::drag (float x)
{
    auto& p = editor.picked;
    const auto at = juce::jlimit (0.0, editor.songLength(), sampleAt (x));
    if (dragging == Drag::song)
    {
        const auto wasListening = std::exchange (editor.isListening, false); // until it's let go
        editor.jumpTo (at);
        editor.isListening = wasListening;
        return;
    }
    if (! p.isLoop)
    {
        const auto wasListening = std::exchange (editor.isListening, false);
        if (dragging == Drag::start)
            editor.pickSound (juce::jmin (at, p.to - 0.02 * editor.song->rate), p.to);
        else if (dragging == Drag::end)
            editor.pickSound (p.from, at);
        else if (std::abs (xOf (at) - xOf (anchor)) > 4.0f)
            editor.pickSound (juce::jmin (at, anchor), juce::jmax (at, anchor));
        editor.isListening = wasListening;
        return;
    }

    const auto& beats = p.beats.at;
    const auto last = beats.size() - 1;
    const auto end = p.first + p.count;
    // The line nearest to the finger, for the handles
    auto line = editor.beatAt (at);
    if (line < last && at - beats[line] > beats[line + 1] - at)
        ++line;
    if (dragging == Drag::start)
    {
        p.first = juce::jlimit (end > mostBeats ? end - mostBeats : 0, end - 1, line);
        p.count = end - p.first;
    }
    else if (dragging == Drag::end)
        p.count = juce::jlimit (p.first + 1, juce::jmin (last, p.first + mostBeats), line) - p.first;
    else
    {
        // Every beat from the one that was pressed to this one, once it's another
        const auto one = juce::jmin (editor.beatAt (anchor), last - 1), other = juce::jmin (editor.beatAt (at), last - 1);
        if (one == other && std::abs (xOf (at) - xOf (anchor)) < 12.0f)
            return;
        if (other >= one)
        {
            p.first = one;
            p.count = juce::jmin (mostBeats, other - one + 1);
        }
        else
        {
            p.first = one - other >= mostBeats ? one + 1 - mostBeats : other;
            p.count = one + 1 - p.first;
        }
    }
    editor.changed (false);
}

void ClipEditor::Wave::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (dragging, Drag::nothing) != Drag::nothing && editor.song != nullptr)
        editor.changed();
}

void ClipEditor::Wave::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (editor.song == nullptr)
        return;
    const auto by = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? -wheel.deltaX : -wheel.deltaY;
    editor.viewStart = juce::jlimit (0.0, juce::jmax (0.0, editor.songLength() - editor.viewLength), editor.viewStart + static_cast<double> (by) * 0.5 * editor.viewLength);
    editor.whole.repaint();
    repaint();
}

//==============================================================================
void ClipEditor::paintBackdrop (juce::Graphics& g) const
{
    const auto& m = machine();
    const auto box = getLocalBounds().toFloat().withTrimmedBottom (8.0f);
    drawPlate (g, box, m.top, m.bottom, 7.0f, 1.3f);
    for (const auto corner : { box.reduced (11.0f).getTopLeft(), box.reduced (11.0f).getTopRight(), box.reduced (11.0f).getBottomLeft(), box.reduced (11.0f).getBottomRight() })
        drawBolt (g, corner, 4.5f);
    g.setColour (m.lettering);
    g.setFont (wide (20.0f));
    g.drawText (picked.isLoop ? "CUT A LOOP" : "CUT A SOUND", 28, 14, 220, 34, juce::Justification::centredLeft, false);
    g.setFont (font (14.0f).withExtraKerningFactor (0.05f));
    const auto over = [&g] (const juce::Component& from, const juce::Component& to, const char* text)
    {
        if (from.isVisible())
            g.drawText (text, from.getBounds().getUnion (to.getBounds()).translated (0, -17).withHeight (16).expanded (40, 0), juce::Justification::centred, false);
    };
    over (kinds, kinds, "CUTS");
    over (bars, bars, "LENGTH");
    over (earlier, later, "MOVE");
    if (halve.isVisible())
        g.drawText ("ARE THE LINES IN THE WRONG PLACE?", halve.getX() - 262, halve.getY(), 250, halve.getHeight(), juce::Justification::centredRight, false);
}

void ClipEditor::paintOverChildren (juce::Graphics& g)
{
    // A display with the name and what's picked, next to the title
    const auto glass = titleArea().toFloat();
    if (! g.getClipBounds().intersects (titleArea()))
        return;
    drawGlass (g, glass, 3.0f);
    auto inside = glass.reduced (12.0f, 0.0f);
    const auto text = summary();
    const auto width = juce::jmin (0.6f * inside.getWidth(), 8.0f + juce::GlyphArrangement::getStringWidth (font (18.0f), text));
    g.setFont (font (18.0f));
    g.setColour (juce::Colour (0xffd6ecff));
    g.drawText (text, inside.removeFromRight (width), juce::Justification::centredRight, true);
    g.setColour (faint);
    g.drawText (file.getFileName(), inside.withTrimmedRight (12.0f), juce::Justification::centredLeft, true);
    drawReflection (g, glass, 3.0f);
}

juce::Rectangle<int> ClipEditor::titleArea() const { return { 232, 13, getWidth() - 232 - 28, 34 }; }

void ClipEditor::resized()
{
    backdrop.setBounds (getLocalBounds());
    auto r = getLocalBounds().withTrimmedBottom (8).reduced (28, 0);
    r.removeFromTop (54);
    whole.setBounds (r.removeFromTop (54));
    r.removeFromTop (8);
    close.setBounds (r.removeFromTop (246));
    r.removeFromTop (26);
    auto row = r.removeFromTop (40);
    kinds.setBounds (row.removeFromLeft (170));
    row.removeFromLeft (18);
    bars.setBounds (row.removeFromLeft (264));
    row.removeFromLeft (18);
    earlier.setBounds (row.removeFromLeft (38));
    row.removeFromLeft (4);
    later.setBounds (row.removeFromLeft (38));
    useButton.setBounds (row.removeFromRight (150));
    row.removeFromRight (8);
    cancel.setBounds (row.removeFromRight (80));
    row.removeFromRight (20);
    listenButton.setBounds (row.removeFromRight (110));
    r.removeFromTop (18);
    row = r.removeFromTop (32);
    row.removeFromLeft (262);
    halve.setBounds (row.removeFromLeft (120));
    row.removeFromLeft (4);
    divide.setBounds (row.removeFromLeft (120));
    row.removeFromLeft (4);
    offbeat.setBounds (row.removeFromLeft (130));
    row.removeFromLeft (14);
    nudgeBack.setBounds (row.removeFromLeft (38));
    row.removeFromLeft (4);
    nudgeOn.setBounds (row.removeFromLeft (38));
}
