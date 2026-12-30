#include "MainComponent.h"

#include "Export.h"
#include "ProjectFile.h"

using namespace look;

namespace
{
const juce::Rectangle<int> tempoArea { 398, 10, 112, 40 }, messageArea { 566, 10, 284, 40 }, deck { 10, 60, 1260, 652 }, screen { 24, 72, 1232, 146 };
} // namespace

MainComponent::MainComponent (Studio& s)
    : studio (s), controller (s), song (s), path (s), modes ({ "Loops", "Track" }, amber)
{
    juce::LookAndFeel::setDefaultLookAndFeel (&theme);
    setLookAndFeel (&theme);
    studio.setPlaysTrack (false);

    newTrack.onClick = [this] { chooseNew(); };
    open.onClick = [this] { afterSaving ([this] { chooseOpen(); }); };
    save.onClick = [this] { chooseSave(); };
    save.setTooltip ("Ctrl+S");
    modes.onChoose = [this] (int mode) { studio.setPlaysTrack (mode == 1); };
    record.setTooltip ("Play with the pads, and it's written into the track");
    record.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffff3d24));
    record.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    record.onClick = [this]
    {
        studio.toggleRecord();
        say (studio.isRecording() ? "Recording. Play with the pads" : "Recorded. Press Play to hear it");
    };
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
        studio.keepSession();
        if (onRestart)
            onRestart (updater.app);
    };

    controller.onEdit = [this] (house::Part part) { openMachine (part); };
    path.onClose = [this] { path.setVisible (false); };
    path.onExport = [this] { exportWav (exporting::wholeTrack); };
    path.onOpenMachine = [this] (house::Part part)
    {
        path.setVisible (false);
        openMachine (part);
    };

    for (auto* c : std::initializer_list<juce::Component*> { &newTrack, &open, &save, &modes, &record, &slower, &faster, &undo, &redo, &exportButton, &sound, &controller, &song })
        addAndMakeVisible (c);
    addChildComponent (showFile);
    addChildComponent (update);
    addChildComponent (path);
    for (auto* c : getChildren())
        c->setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    setSize (width, height);
    studio.addChangeListener (this);
    refresh();
    startTimerHz (30);
}

MainComponent::~MainComponent()
{
    studio.removeChangeListener (this);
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
    path.say (text);
    repaint();
}

void MainComponent::refresh()
{
    const auto blink = ++ticks / 5 % 2 == 0;
    controller.refresh (blink);
    song.refresh();
    if (machine != nullptr)
        machine->refresh();
    if (path.isVisible())
        path.refresh (blink);
    modes.choose (studio.playsTrack() || studio.isRecording() ? 1 : 0);
    record.setToggleState (studio.isRecording(), juce::dontSendNotification);
    record.setButtonText (studio.isRecording() ? "Stop" : "Record");
    undo.setEnabled (studio.canUndo());
    redo.setEnabled (studio.canRedo());
    const auto saving = studio.exportProgress();
    exportButton.setEnabled (! saving);
    path.save.setEnabled (! saving);
    if (saving && ticks % 5 == 0)
        say ("Saving the WAV: " + juce::String (juce::roundToInt (100.0f * *saving)) + "%");
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() > messageUntil)
        say ({});
    if (ticks % 10 == 0)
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

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refresh();
    repaint();
}

void MainComponent::changeTempo (int by)
{
    studio.beginChange();
    studio.change ([by] (house::Settings& s) { s.bpm = juce::jlimit (house::Settings::slowest, house::Settings::fastest, std::round (s.bpm) + static_cast<float> (by)); });
}

//==============================================================================
void MainComponent::openMachine (std::optional<house::Part> part)
{
    machine.reset();
    controller.setVisible (! part);
    if (part)
    {
        machine = std::make_unique<MachineView> (studio, *part);
        // Not straight away, since these come from a button of the machine that's about to go.
        machine->onClose = [this] { juce::MessageManager::callAsync ([safe = SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->openMachine ({}); }); };
        machine->onSwitch = [this] (house::Part p) { juce::MessageManager::callAsync ([safe = SafePointer<MainComponent> (this), p] { if (safe != nullptr) safe->openMachine (p); }); };
        machine->onLoadSample = [this] (std::optional<house::Drum> drum) { chooseSample (drum); };
        machine->onDrop = [this] (std::optional<house::Drum> drum, const juce::File& file) { loadSample (drum, file); };
        addAndMakeVisible (*machine);
        path.toFront (false);
        machine->setBounds (surface());
    }
    repaint();
}

void MainComponent::openPath()
{
    openMachine ({});
    path.setVisible (true);
    path.toFront (false);
    path.restart();
}

void MainComponent::loadSample (std::optional<house::Drum> drum, const juce::File& file)
{
    const auto result = drum ? studio.loadSample (*drum, file) : studio.loadSamplerSound (file);
    if (result.failed())
        return say (result.getErrorMessage(), true);
    say ("Loaded " + file.getFileName());
    if (! studio.engine.isPlaying())
    {
        if (drum)
            studio.engine.tryDrum (*drum);
        else
            studio.engine.tryNote (house::samplerPart, 0);
    }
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

void MainComponent::chooseNew()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("Start from");
    for (std::size_t i = 0; i < house::templates.size(); ++i)
        menu.addItem (static_cast<int> (i) + 1, juce::String (house::templates[i].name) + ": " + house::templates[i].description);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (newTrack), [safe = SafePointer<MainComponent> (this)] (int chosen)
    {
        if (safe != nullptr && chosen > 0)
            safe->afterSaving ([safe, chosen] { safe->startNew (chosen - 1); });
    });
}

void MainComponent::startNew (int index)
{
    studio.newProject (index);
    openPath();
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
            openMachine ({});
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
    chooser = std::make_unique<juce::FileChooser> ("Pick a sound", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg;*.m4a;*.wma");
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
        studio.togglePlay();
    else if (key == juce::KeyPress::homeKey)
        studio.cue();
    else if (key == juce::KeyPress::escapeKey && path.isVisible())
        path.setVisible (false);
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

juce::Rectangle<int> MainComponent::surface() const { return { 24, 230, 1232, 474 }; }

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (table);
    drawPanel (g, deck.toFloat(), juce::Colour (0xff34373a), juce::Colour (0xff1d1f21), 14.0f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (screen.toFloat().expanded (4.0f, 5.0f), 7.0f);

    drawLcd (g, tempoArea.toFloat());
    g.setColour (lcd);
    g.setFont (font (23.0f));
    g.drawText (juce::String (juce::roundToInt (studio.settings().bpm)) + " BPM", tempoArea, juce::Justification::centred, false);

    drawLcd (g, messageArea.toFloat());
    g.setColour (messageIsProblem && message.isNotEmpty() ? juce::Colour (0xffff9a7a) : lcd);
    g.setFont (font (18.0f));
    const auto area = messageArea.reduced (10, 2).withTrimmedRight (showFile.isVisible() ? 70 : 0);
    g.drawFittedText (message.isNotEmpty() ? message : studio.name() + (studio.hasUnsavedChanges() ? " (not saved)" : ""), area, juce::Justification::centredLeft, 2, 0.75f);
}

void MainComponent::resized()
{
    const auto put = [] (juce::Component& c, int x, int w) { c.setBounds (x, 10, w, 42); };
    put (newTrack, 10, 54);
    put (open, 68, 56);
    put (save, 128, 56);
    put (modes, 196, 132);
    put (slower, 362, 32);
    put (faster, 514, 32);
    showFile.setBounds (messageArea.getRight() - 70, 14, 64, 34);
    put (undo, 860, 60);
    put (redo, 924, 60);
    put (record, 996, 76);
    put (exportButton, 1080, 122);
    put (sound, 1208, 62);
    update.setBounds (messageArea.reduced (2, 3).withTrimmedLeft (110));
    song.setBounds (screen);
    controller.setBounds (surface());
    path.setBounds (getLocalBounds());
    if (machine != nullptr)
        machine->setBounds (surface());
}
