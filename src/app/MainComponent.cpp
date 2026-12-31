#include "MainComponent.h"

#include "Export.h"
#include "ProjectFile.h"

using namespace look;

namespace
{
const juce::Rectangle<int> displayArea { 214, 12, 372, 44 }, tempoArea { 890, 12, 118, 44 }, songArea { 14, 72, 1332, 150 }, deckArea { 12, 234, 226, 562 };
constexpr auto noTrackYet = "The track is empty. Click in its lanes, or press Record";
} // namespace

void ProjectDisplay::show (const juce::String& t, bool isUnsaved, bool isMessage, bool isProblem)
{
    if (t == text && isUnsaved == unsaved && isMessage == message && isProblem == problem)
        return;
    text = t;
    unsaved = isUnsaved;
    message = isMessage;
    problem = isProblem;
    repaint();
}

void ProjectDisplay::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (4.0f);
    drawGlass (g, r, 3.0f);
    auto inside = r.reduced (10.0f, 0.0f);
    const auto arrow = inside.removeFromRight (18.0f).withSizeKeepingCentre (12.0f, 7.0f);
    juce::Path sign;
    sign.addTriangle (arrow.getTopLeft(), arrow.getTopRight(), { arrow.getCentreX(), arrow.getBottom() });
    g.setColour (highlighted ? juce::Colours::white : amber);
    g.fillPath (sign);
    if (! message)
    {
        g.setColour (faint);
        g.setFont (font (14.0f).withExtraKerningFactor (0.06f));
        g.drawText (unsaved ? "NOT SAVED" : "", inside.removeFromRight (72.0f).withTrimmedRight (6.0f), juce::Justification::centredRight, false);
    }
    g.setColour (problem ? juce::Colour (0xffff8a70) : juce::Colour (0xffd6ecff));
    g.setFont (font (message ? 17.0f : 20.0f));
    g.drawFittedText (text, inside.toNearestInt(), juce::Justification::centredLeft, message ? 2 : 1, 0.75f);
    drawReflection (g, r, 3.0f);
}

void TempoDisplay::show (int bpm)
{
    if (std::exchange (tempo, bpm) != bpm)
        repaint();
}

void TempoDisplay::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (4.0f);
    drawGlass (g, r, 3.0f);
    drawDigits (g, juce::String (tempo), 3, r.withTrimmedRight (34.0f), 25.0f, hot);
    g.setColour (hot.withAlpha (0.8f));
    g.setFont (font (15.0f));
    g.drawText ("BPM", r.withTrimmedLeft (r.getWidth() - 36.0f).withTrimmedBottom (5.0f), juce::Justification::centredBottom, false);
    drawReflection (g, r, 3.0f);
}

//==============================================================================
MainComponent::MainComponent (Studio& s)
    : studio (s), deck (s), mixer (s), song (s), views ({ "Mixer", "Drums", "Bass", "Lead", "Sampler" }, amber), backdrop ([this] (juce::Graphics& g) { paintBackdrop (g); })
{
    juce::LookAndFeel::setDefaultLookAndFeel (&theme);
    setLookAndFeel (&theme);
    studio.setPlaysTrack (false);

    projects.setTooltip ("Start again, or listen to a sample project");
    projects.onClick = [this] { chooseProject(); };
    open.onClick = [this] { afterSaving ([this] { chooseOpen(); }); };
    save.onClick = [this] { chooseSave(); };
    save.setTooltip ("Ctrl+S");
    deck.onPlay = [this] { togglePlay(); };
    deck.onRecord = [this] { toggleRecord(); };
    views.buttons[0]->setColour (juce::TextButton::buttonOnColourId, silk);
    for (std::size_t i = 0; i < parts::all.size(); ++i)
        views.buttons[static_cast<int> (i) + 1]->setColour (juce::TextButton::buttonOnColourId, parts::all[i].light);
    views.onChoose = [this] (int view) { openMachine (view == 0 ? std::nullopt : std::optional (static_cast<house::Part> (view - 1))); };
    slower.setTooltip ("Slower");
    faster.setTooltip ("Faster");
    slower.setRepeatSpeed (400, 90);
    faster.setRepeatSpeed (400, 90);
    slower.onClick = [this] { changeTempo (-1); };
    faster.onClick = [this] { changeTempo (1); };
    undo.setTooltip ("Ctrl+Z");
    redo.setTooltip ("Ctrl+Y");
    undo.onClick = [this] { studio.undo(); };
    redo.onClick = [this] { studio.redo(); };
    exportButton.setColour (juce::TextButton::buttonColourId, amber);
    exportButton.setColour (juce::TextButton::textColourOffId, ink);
    exportButton.setTooltip ("For rekordbox, or anywhere else");
    exportButton.onClick = [this] { chooseExport(); };
    sound.setTooltip ("Choose speakers or headphones");
    sound.onClick = [this] { if (onSoundSettings) onSoundSettings(); };
    showFile.onClick = [this] { messageFile.revealToUser(); };
    update.setColour (juce::TextButton::buttonColourId, go);
    update.setColour (juce::TextButton::textColourOffId, ink);
    update.onClick = [this]
    {
        if (updater.status().state != Updater::State::installed)
            return updater.install();
        studio.keepSession (true);
        if (onRestart)
            onRestart (updater.app);
    };

    addAndMakeVisible (backdrop);
    for (auto* c : std::initializer_list<juce::Component*> { &projects, &tempo, &open, &save, &slower, &faster, &undo, &redo, &exportButton, &sound, &song, &deck, &views, &mixer })
        addAndMakeVisible (c);
    addChildComponent (showFile);
    addChildComponent (update);
    for (auto* c : getChildren())
        c->setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setSize (width, height);
    openMachine (house::drumPart); // where a track begins
}

MainComponent::~MainComponent()
{
    cutter.reset();
    machine.reset();
    setLookAndFeel (nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

//==============================================================================
void MainComponent::say (const juce::String& text, bool isProblem, const juce::File& toShow)
{
    message = text;
    messageIsProblem = isProblem;
    messageFile = toShow;
    messageUntil = juce::Time::getMillisecondCounter() + (isProblem || toShow != juce::File() ? 15000u : 5000u);
    showFile.setVisible (toShow != juce::File());
}

void MainComponent::refresh()
{
    const auto time = juce::Time::getMillisecondCounter();
    deck.refresh();
    song.refresh();
    if (cutter != nullptr)
        cutter->refresh();
    if (machine != nullptr)
    {
        if (cutter == nullptr)
            machine->refresh();
    }
    else
        mixer.refresh (time / 170 % 2 == 0);
    undo.setEnabled (studio.canUndo());
    redo.setEnabled (studio.canRedo());
    const auto saving = studio.exportProgress();
    exportButton.setEnabled (! saving);
    if (saving && time - lastProgress > 150)
    {
        lastProgress = time;
        say ("Saving the WAV: " + juce::String (juce::roundToInt (100.0f * *saving)) + "%");
    }
    if (message.isNotEmpty() && time > messageUntil)
        say ({});
    projects.show (message.isNotEmpty() ? message : studio.name(), studio.hasUnsavedChanges(), message.isNotEmpty(), message.isNotEmpty() && messageIsProblem);
    tempo.show (juce::roundToInt (studio.settings().bpm));
    showUpdates();
}

void MainComponent::showUpdates()
{
    const auto s = updater.status();
    const auto isOffered = s.release.version.isNotEmpty() && s.state != Updater::State::checking;
    update.setVisible (isOffered);
    if (! isOffered)
        return; // no internet is no reason to bother anyone
    update.setEnabled (s.state != Updater::State::downloading);
    update.setButtonText (s.state == Updater::State::downloading ? "Updating " + juce::String (juce::roundToInt (100.0f * s.progress)) + "%"
                          : s.state == Updater::State::installed ? juce::String ("Restart to update")
                          : s.state == Updater::State::failed    ? juce::String ("Try the update again")
                                                                 : "Update to " + s.release.version);
    update.setTooltip (s.error);
}

void MainComponent::togglePlay()
{
    if (studio.playsTrack() && ! studio.engine.isPlaying() && house::lengthOf (studio.settings().song) == 0)
        return say (noTrackYet);
    studio.togglePlay();
}

void MainComponent::toggleRecord()
{
    studio.toggleRecord();
    if (studio.isRecording())
        openMachine ({}); // the pads are there
    say (studio.isRecording() ? "Recording. Play with the pads" : "Recorded. Press Play to hear it");
}

void MainComponent::changeTempo (int by)
{
    studio.beginChange();
    studio.change ([by] (house::Settings& s) { s.bpm = juce::jlimit (house::Settings::slowest, house::Settings::fastest, std::round (s.bpm) + static_cast<float> (by)); });
}

//==============================================================================
void MainComponent::openMachine (std::optional<house::Part> part)
{
    closeCutter();
    if (part && machine != nullptr && machine->part == *part)
        return;
    machine.reset();
    mixer.setVisible (! part);
    views.choose (part ? static_cast<int> (*part) + 1 : 0);
    if (part)
    {
        machine = std::make_unique<MachineView> (studio, *part);
        machine->onLoadSample = [this] (std::optional<house::Drum> drum) { chooseSample (drum); };
        machine->onDrop = [this] (std::optional<house::Drum> drum, const juce::File& file) { loadSample (drum, file); };
        machine->canTrim = [this] { return canTrim(); };
        machine->onTrim = [this] { if (canTrim()) openCutter (lastCut->file, lastCut->choice); };
        addAndMakeVisible (*machine);
        machine->setBounds (surface());
    }
    refresh();
}

void MainComponent::loadSample (std::optional<house::Drum> drum, const juce::File& file)
{
    if (! drum)
        return openCutter (file);
    const auto result = studio.loadSample (*drum, file);
    if (result.failed())
        return say (result.getErrorMessage(), true);
    say ("Loaded " + file.getFileName());
    if (! studio.engine.isPlaying())
        studio.engine.tryDrum (*drum);
}

void MainComponent::openCutter (const juce::File& file, std::optional<ClipEditor::Choice> choice)
{
    openMachine (house::samplerPart);
    cutter = std::make_unique<ClipEditor> (studio, file, std::move (choice));
    cutter->onCancel = [safe = SafePointer<MainComponent> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeCutter(); }); };
    cutter->onProblem = [safe = SafePointer<MainComponent> (this), of = SafePointer<ClipEditor> (cutter.get())] (const juce::String& text)
    {
        if (safe == nullptr || of == nullptr || safe->cutter.get() != of.getComponent())
            return;
        safe->closeCutter();
        safe->say (text, true);
    };
    cutter->onUse = [this] (house::SamplePtr clip)
    {
        studio.setSamplerSound (clip);
        lastCut = LastCut { clip, cutter->file, cutter->choice() };
        cutter->listen (false);
        const auto& steps = studio.settings().noteLoops[house::samplerPart][static_cast<std::size_t> (studio.settings().loop[house::samplerPart])];
        say (! clip->isLoop() ? "The sound is in the sampler" : steps[0].note >= 0 ? "The loop is in the sampler. Press Play" : "The loop is in the sampler. Light up step 1 to play all of it");
        if (! clip->isLoop() && ! studio.engine.isPlaying())
            studio.engine.tryNote (house::samplerPart, 0);
        cutter->onCancel(); // once its button is done with it
    };
    addAndMakeVisible (*cutter);
    cutter->setBounds (surface());
    machine->setVisible (false); // so that nothing is dropped on it, or painted behind
}

void MainComponent::closeCutter()
{
    cutter.reset();
    if (machine != nullptr)
        machine->setVisible (true);
}

void MainComponent::exportWav (int bars)
{
    studio.exportWav (bars, [safe = SafePointer<MainComponent> (this)] (const Studio::Exported& done)
    {
        if (safe == nullptr)
            return;
        if (done.result.failed())
            return safe->say (done.result.getErrorMessage(), true);
        safe->say ("Saved " + done.file.getFileName() + " in Music", false, done.file);
    });
}

//==============================================================================
void MainComponent::afterSaving (std::function<void()> next)
{
    if (! studio.hasUnsavedChanges())
        return next();
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                                     .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                     .withTitle ("Jaquitas")
                                                     .withMessage ("Do you want to save " + studio.name() + " first?")
                                                     .withButton ("Save", 1)
                                                     .withButton ("Don't save", 2)
                                                     .withButton ("Cancel", 0)
                                                     .withAssociatedComponent (this),
                                                 [safe = SafePointer<MainComponent> (this), next] (int answer)
                                                 {
                                                     if (safe == nullptr)
                                                         return;
                                                     if (answer == 1)
                                                         safe->chooseSave (next);
                                                     else if (answer == 2)
                                                         next();
                                                 });
}

void MainComponent::chooseProject()
{
    constexpr int empty = 1, last = 2, firstSample = 10;
    juce::PopupMenu menu;
    menu.addItem (empty, "New, empty track");
    if (studio.hasLastSession())
        menu.addItem (last, "Carry on with last time's track");
    menu.addSectionHeader ("Sample projects");
    for (std::size_t i = 0; i < house::templates.size(); ++i)
        menu.addItem (firstSample + static_cast<int> (i), juce::String (house::templates[i].name) + ": " + house::templates[i].description);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (projects).withMinimumWidth (projects.getWidth()), [safe = SafePointer<MainComponent> (this)] (int chosen)
    {
        if (safe == nullptr || chosen == 0)
            return;
        safe->afterSaving ([safe, chosen]
        {
            auto& s = safe->studio;
            if (chosen == last)
            {
                if (const auto result = s.openLastSession(); result.failed())
                    return safe->say (result.getErrorMessage(), true);
            }
            else if (chosen == empty)
                s.newProject();
            else
                s.newProject (chosen - firstSample);
            safe->started();
        });
    });
}

/** An empty track begins with its drums, and one that's finished is best heard as a whole. */
void MainComponent::started()
{
    const auto isEmpty = house::lengthOf (studio.settings().song) == 0;
    studio.setPlaysTrack (! isEmpty);
    openMachine (isEmpty ? std::optional (house::drumPart) : std::nullopt);
}

void MainComponent::chooseOpen()
{
    studio.folders.projects.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open a track", studio.file() == juce::File() ? studio.folders.projects : studio.file(), "*" + projectfile::extension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        if (c.getResult() == juce::File())
            return;
        if (const auto result = studio.open (c.getResult()); result.failed())
            say (result.getErrorMessage(), true);
        else
            started();
    });
}

void MainComponent::chooseSave (std::function<void()> afterwards)
{
    const auto saveTo = [this, afterwards] (const juce::File& file)
    {
        if (const auto result = studio.saveAs (file); result.failed())
            return say (result.getErrorMessage(), true);
        say ("Saved " + studio.name());
        if (afterwards)
            afterwards();
    };
    if (studio.file() != juce::File())
        return saveTo (studio.file());
    studio.folders.projects.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Give your track a name", studio.folders.projects.getChildFile (studio.name() + projectfile::extension), "*" + projectfile::extension);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [saveTo] (const juce::FileChooser& c)
                          {
                              if (c.getResult() != juce::File())
                                  // Not from in here, as what comes next may open another one of these.
                                  juce::MessageManager::callAsync ([saveTo, file = c.getResult()] { saveTo (file); });
                          });
}

void MainComponent::chooseExport()
{
    const auto bpm = static_cast<double> (studio.settings().bpm);
    const auto time = [bpm] (int bars)
    {
        const auto seconds = juce::roundToInt (bars * 240.0 / bpm);
        return " (" + juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2) + ")";
    };
    const auto length = house::lengthOf (studio.settings().song);
    juce::PopupMenu menu;
    menu.addItem (1, "The whole track" + time (length), length > 0);
    menu.addSeparator();
    for (const auto bars : { 8, 16, 32 })
        menu.addItem (1 + bars, juce::String (bars) + " bars of the loops" + time (bars));
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (exportButton), [safe = SafePointer<MainComponent> (this)] (int chosen)
    {
        if (safe != nullptr && chosen > 0)
            safe->exportWav (chosen == 1 ? exporting::wholeTrack : chosen - 1);
    });
}

void MainComponent::chooseSample (std::optional<house::Drum> drum)
{
    chooser = std::make_unique<juce::FileChooser> (drum ? "Pick a sound" : "Pick a song or a sound", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.m4a;*.wma");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, drum] (const juce::FileChooser& c)
    {
        if (c.getResult() != juce::File())
            loadSample (drum, c.getResult());
    });
}

//==============================================================================
bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    const auto isCtrl = [&key] (int code) { return key == juce::KeyPress (code, juce::ModifierKeys::commandModifier, 0); };
    if (key == juce::KeyPress::spaceKey)
        togglePlay();
    else if (key == juce::KeyPress::homeKey)
        studio.cue();
    else if (key == juce::KeyPress::escapeKey && cutter != nullptr)
        closeCutter();
    else if (key == juce::KeyPress::returnKey && cutter != nullptr && cutter->isReady())
        cutter->use();
    else if (key == juce::KeyPress::escapeKey && machine != nullptr)
        openMachine ({});
    else if (isCtrl ('z'))
        studio.undo();
    else if (isCtrl ('y'))
        studio.redo();
    else if (isCtrl ('s'))
        chooseSave();
    else if (isCtrl ('o'))
        afterSaving ([this] { chooseOpen(); });
    else
        return false;
    return true;
}

juce::Rectangle<int> MainComponent::surface() const { return { 246, 276, 1102, 520 }; }

void MainComponent::paint (juce::Graphics& g) { g.fillAll (chassis); }

void MainComponent::paintBackdrop (juce::Graphics& g) const
{
    const auto all = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff232529), juce::Colour (0xff101113), all));
    g.fillRect (all);
    drawPlate (g, all.withHeight (66.0f).expanded (2.0f, 0.0f).withTrimmedTop (-4.0f), juce::Colour (0xff3a3d42), juce::Colour (0xff232528), 0.0f);

    g.setColour (juce::Colours::black.withAlpha (0.7f)); // engraved
    g.setFont (wide (19.0f));
    g.drawText ("JAQUITAS", 20, 13, 190, 24, juce::Justification::centredLeft, false);
    g.setColour (juce::Colours::white);
    g.drawText ("JAQUITAS", 20, 14, 190, 24, juce::Justification::centredLeft, false);
    g.setColour (amber);
    g.setFont (font (14.0f).withExtraKerningFactor (0.16f));
    g.drawText ("HOUSE MUSIC STUDIO", 20, 38, 190, 16, juce::Justification::centredLeft, false);
}

void MainComponent::resized()
{
    backdrop.setBounds (getLocalBounds());
    const auto put = [] (juce::Component& c, int x, int w) { c.setBounds (x, 14, w, 40); };
    projects.setBounds (displayArea);
    showFile.setBounds (displayArea.getRight() - 96, 18, 72, 32);
    put (open, 594, 62);
    put (save, 658, 62);
    put (undo, 734, 56);
    put (redo, 792, 56);
    put (slower, 856, 34);
    tempo.setBounds (tempoArea);
    put (faster, 1008, 34);
    put (update, 1050, 138);
    put (sound, 1194, 60);
    put (exportButton, 1256, 92);
    song.setBounds (songArea);
    deck.setBounds (deckArea);
    views.setBounds (246, 234, 1102, 38);
    mixer.setBounds (surface());
    if (machine != nullptr)
        machine->setBounds (surface());
    if (cutter != nullptr)
        cutter->setBounds (surface());
}
