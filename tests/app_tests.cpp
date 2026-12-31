#include "app/AudioOutput.h"
#include "app/Export.h"
#include "app/MainComponent.h"
#include "app/ProjectFile.h"

#include <juce_cryptography/juce_cryptography.h>

#include <iostream>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
    failures += ok ? 0 : 1;
}

/** A folder that goes away again. */
struct Scratch
{
    juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("jaquitas test", "");
    Scratch() { folder.createDirectory(); }
    ~Scratch() { folder.deleteRecursively(); }
    Studio::Folders folders() const { return { folder.getChildFile ("projects"), folder.getChildFile ("exports"), folder.getChildFile ("app").getChildFile ("Last session.jaquitas") }; }
};

juce::File writeTone (const juce::File& file, int channels, double rate, double seconds)
{
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions {}.withSampleRate (rate).withNumChannels (channels).withBitsPerSample (16));
    juce::AudioBuffer<float> buffer (channels, static_cast<int> (rate * seconds));
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            buffer.setSample (c, i, 0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * (440.0 + 110.0 * c) * i / rate)));
    writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    return file;
}

void run (house::Engine& engine, double seconds)
{
    std::array<float, 480> left {}, right {};
    for (int i = 0; i < static_cast<int> (seconds * 100.0); ++i)
        engine.process (left.data(), right.data(), 480);
}

/** The answer comes from the message loop, which has to run for it. */
Studio::Exported exportFrom (Studio& studio)
{
    std::optional<Studio::Exported> answer;
    studio.exportWav (8, [&answer] (const Studio::Exported& e)
    {
        answer = e;
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();
    return *answer;
}

//==============================================================================
void testProjectFiles()
{
    const Scratch scratch;
    auto project = house::makeTemplate (2);
    auto& s = project.settings;
    s.bpm = 128.5f;
    s.swing = 0.123f;
    s.on = { true, false, true, false };
    s.loop = { 3, 2, 1, 0 };
    s.lead = { house::LeadSound::triangle, false, 0.9f, 0.8f, 1, 0.11f, 0.12f, 0.13f, 0.14f, 0.15f, 0.16f, 0.17f, 0.18f, 0.19f };
    s.bass = { house::BassSound::square, 0.21f, 0.22f, 0.23f, 0.24f, -1, 0.25f, 0.26f, 0.27f, 0.28f, 0.29f, 0.31f, 0.32f, 0.33f };
    s.drumPitch = 0.41f;
    s.sampler = { true, 0.25f, 0.1f, 0.6f };
    s.channels[2] = { 0.1f, 0.2f, 0.3f, 0.4f, 0.6f, 0.7f, 0.8f };
    s.drums[3] = { 0.11f, 0.22f, 0.33f };
    house::surprise (s, house::bassPart, 1, 77);
    house::surprise (s, house::drumPart, 2, 78);
    s.song[1][191] = 3;
    check (projectfile::loadSample (project.samples[0], writeTone (scratch.folder.getChildFile (juce::CharPointer_UTF8 ("Bl\xc3\xa5 tromme.wav")), 1, 44100.0, 0.5)).wasOk(), "a sound is loaded");
    check (projectfile::loadSample (project.samplerSound, writeTone (scratch.folder.getChildFile ("two.wav"), 2, 48000.0, 0.5)).wasOk(), "and one in stereo");
    check (project.samplerSound->right.size() == 24000 && project.samples[0]->right.empty(), "with both of its sides");

    const auto file = scratch.folder.getChildFile ("track.jaquitas");
    check (projectfile::save (project, file).wasOk(), "a project is saved");
    house::Project loaded;
    check (projectfile::load (loaded, file).wasOk(), "and opened");
    check (loaded.settings == project.settings, "with every setting as it was");
    check (loaded.samples[0]->left == project.samples[0]->left && loaded.samples[0]->name == project.samples[0]->name && juce::exactlyEqual (loaded.samples[0]->rate, 44100.0)
               && loaded.samplerSound->right == project.samplerSound->right && loaded.samples[1] == nullptr,
           "and the user's own sounds inside it");
    for (int i = 0; i < static_cast<int> (house::templates.size()); ++i)
    {
        check (projectfile::save (house::makeTemplate (i), file).wasOk() && projectfile::load (loaded, file).wasOk() && loaded == house::makeTemplate (i), "template " + juce::String (i + 1) + " survives saving");
    }

    // Files that went wrong
    projectfile::save (project, file);
    juce::MemoryBlock data;
    file.loadFileAsData (data);
    const auto before = loaded;
    int refused = 0;
    juce::Random random (4);
    for (int i = 0; i < 60; ++i)
    {
        auto broken = data;
        if (i < 20)
            broken.setSize (static_cast<std::size_t> (random.nextInt (static_cast<int> (data.getSize()))));
        else
            for (int k = 0; k < 40; ++k)
                broken[random.nextInt (static_cast<int> (data.getSize()))] = static_cast<char> (random.nextInt (256));
        const auto bad = scratch.folder.getChildFile ("bad.jaquitas");
        bad.replaceWithData (broken.getData(), broken.getSize());
        loaded = before;
        if (projectfile::load (loaded, bad).failed())
        {
            ++refused;
            if (! (loaded == before))
                check (false, "a file that's refused changes nothing");
        }
    }
    check (refused >= 20, "damaged files are refused without crashing: " + juce::String (refused) + " of 60");

    const auto withJson = [&] (const juce::String& json)
    {
        juce::ZipFile::Builder zip;
        zip.addEntry (std::make_unique<juce::MemoryInputStream> (json.toRawUTF8(), json.getNumBytesAsUTF8(), true), 6, "project.json", {});
        const auto odd = scratch.folder.getChildFile ("odd.jaquitas");
        odd.deleteFile();
        juce::FileOutputStream out (odd);
        zip.writeToStream (out, nullptr);
        out.flush();
        return projectfile::load (loaded, odd);
    };
    check (withJson ("{\"format\": 4}").getErrorMessage().contains ("newer version"), "a project from a newer version says so");
    check (withJson (R"({"format": 1, "bpm": 1e30, "swing": -4, "kit": "606", "parts": {"bass": {"loop": 99, "loops": [{"notes": "99zz"}], "song": "9123"}}})").wasOk()
               && juce::exactlyEqual (loaded.settings.bpm, house::Settings::fastest) && juce::exactlyEqual (loaded.settings.swing, 0.0f) && loaded.settings.loop[1] == 3
               && loaded.settings.noteLoops[1][0][0].note == -1 && loaded.settings.song[1][0] == -1 && loaded.settings.song[1][1] == 1,
           "values that make no sense are put right");
    check (withJson (R"({"format": 1, "bass": {"wave": "acid", "brightness": 0.28, "squelch": 0.8, "bite": 0.6, "length": 0.3}, "lead": {"wave": "stab", "chords": true, "tone": 0.4, "length": 0.2}})").wasOk()
               && loaded.settings.bass == house::BassSound { house::BassSound::saw, 0.28f, 0.8f, 0.6f, 0.3f } && loaded.settings.lead == house::LeadSound { house::LeadSound::saw, true, 0.4f, 0.2f }
               && juce::exactlyEqual (loaded.settings.drumPitch, 0.5f),
           "a project from 0.1.0 opens with the new knobs where they change nothing");
    const auto text = scratch.folder.getChildFile ("notes.wav");
    text.replaceWithText ("this isn't a sound");
    house::SamplePtr none;
    check (projectfile::loadSample (none, text).failed() && none == nullptr, "something that isn't a sound is refused");
    projectfile::loadSample (none, writeTone (scratch.folder.getChildFile ("long.wav"), 1, 8000.0, 30.0));
    check (none->left.size() == 160000, "long sounds are cut to twenty seconds");
}

void testExport()
{
    const Scratch scratch;
    const juce::Time day (2026, 11, 30, 12, 0);
    const auto first = exporting::nextFile (scratch.folder, "My track", day);
    check (first.getFileName() == "My track_301226.wav", "named after the track and the day: " + first.getFileName());
    first.create();
    const auto second = exporting::nextFile (scratch.folder, "My track", day);
    second.create();
    check (second.getFileName() == "My track_301226_rev2.wav" && exporting::nextFile (scratch.folder, "My track", day).getFileName() == "My track_301226_rev3.wav", "with a new number for later ones");

    const auto project = house::makeTemplate (0);
    const auto read = [] (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (file));
    };
    const auto file = scratch.folder.getChildFile ("loops.wav");
    check (exporting::toWav (project, 8, file).wasOk(), "eight bars are written");
    const auto loops = read (file);
    const auto bars = 8 * 240.0 / 124.0;
    check (loops->bitsPerSample == 24 && juce::exactlyEqual (loops->sampleRate, 44100.0) && loops->numChannels == 2, "at 24 bits and 44.1 kHz, in stereo");
    const auto seconds = static_cast<double> (loops->lengthInSamples) / 44100.0;
    check (seconds > bars && seconds < bars + 8.0, "with the last sounds ringing out: " + juce::String (seconds, 2) + " seconds");
    juce::AudioBuffer<float> start (2, 400), end (2, 400);
    loops->read (&start, 0, 400, 0, true, true);
    loops->read (&end, 0, 400, loops->lengthInSamples - 400, true, true);
    check (start.getMagnitude (0, 40) > 0.005f && start.getMagnitude (0, 400) > 0.1f, "the first beat is at the very start");
    check (end.getMagnitude (0, 400) < 0.0002f, "and it ends in silence");

    auto shorter = project;
    shorter.settings.song = house::Settings::silence();
    check (exporting::toWav (shorter, exporting::wholeTrack, file).failed(), "an empty track isn't written");
    for (std::size_t bar = 0; bar < 4; ++bar)
        shorter.settings.song[house::drumPart][bar] = 0;
    check (exporting::toWav (shorter, exporting::wholeTrack, file).wasOk(), "a track is written");
    const auto track = static_cast<double> (read (file)->lengthInSamples) / 44100.0;
    check (track > 4 * 240.0 / 124.0 && track < 4 * 240.0 / 124.0 + 2.0, "as long as it is: " + juce::String (track, 2) + " seconds");
    check (exporting::toWav (project, 8, scratch.folder.getChildFile ("loops.wav").getChildFile ("no.wav")).failed(), "a folder that can't be written to is reported");
}

void testStudio()
{
    const Scratch scratch;
    const auto file = scratch.folder.getChildFile ("projects").getChildFile ("one.jaquitas");
    {
        Studio studio (scratch.folders());
        const auto start = studio.project();
        check (! studio.canUndo() && ! studio.hasUnsavedChanges(), "a new studio has nothing to undo or save");
        studio.beginChange();
        for (int i = 0; i < 20; ++i)
            studio.change ([i] (house::Settings& s) { s.swing = 0.01f * static_cast<float> (i); });
        studio.pressPad (house::drumPart, 2);
        check (studio.settings().loop[0] == 2 && studio.hasUnsavedChanges(), "a pad chooses its loop");
        studio.pressPad (house::drumPart, 2);
        check (! studio.settings().on[0], "and turns it off when it's pressed again");
        studio.undo();
        studio.undo();
        studio.undo();
        check (studio.project() == start && ! studio.canUndo(), "turning a knob is one step to undo");
        studio.redo();
        check (juce::exactlyEqual (studio.settings().swing, 0.19f) && studio.canRedo(), "and to redo");

        check (studio.loadSample (house::clap, writeTone (scratch.folder.getChildFile ("clap.wav"), 1, 44100.0, 0.1)).wasOk(), "a drum gets the user's own sound");
        check (studio.saveAs (file).wasOk() && ! studio.hasUnsavedChanges() && studio.name() == "one", "the project is saved");
        studio.pressPad (house::leadPart, 1);
    }
    const auto isBlank = [] (const Studio& s) { return s.project() == house::makeBlank() && ! s.hasUnsavedChanges() && s.file() == juce::File(); };
    {
        Studio studio (scratch.folders());
        check (isBlank (studio) && studio.hasLastSession(), "the next session starts with a blank slate");
    }
    {
        Studio studio (scratch.folders());
        check (studio.hasLastSession() && studio.openLastSession().wasOk(), "looking in without changing anything doesn't lose the track from before");
        check (studio.settings().loop[house::leadPart] == 1 && studio.file() == file && studio.hasUnsavedChanges() && studio.project().samples[house::clap] != nullptr,
               "which is as it was left, saved or not");
        check (studio.open (file).wasOk() && studio.settings().loop[house::leadPart] == 0 && ! studio.hasUnsavedChanges(), "and the file is as it was saved");
        check (studio.open (scratch.folder.getChildFile ("gone.jaquitas")).failed() && studio.file() == file, "a file that's gone changes nothing");
        const auto exported = exportFrom (studio);
        check (exported.result.wasOk() && exported.file.getParentDirectory() == scratch.folder.getChildFile ("exports") && exported.file.getFileName().startsWith ("one_"), "exports have a folder of their own");
        studio.newProject (1);
        check (studio.name() == "Deep house" && ! studio.hasUnsavedChanges(), "a sample project opens under its own name");
        studio.pressPad (house::leadPart, 3);
        studio.keepSession (true);
    }
    {
        Studio studio (scratch.folders());
        check (studio.settings().loop[house::leadPart] == 3 && studio.hasUnsavedChanges(), "after an update it carries on by itself");
        studio.newProject();
        check (isBlank (studio), "and a new track is empty");
    }
}

void testRecording()
{
    const Scratch scratch;
    Studio studio (scratch.folders());
    studio.engine.prepare (48000.0);
    studio.newProject (0);
    studio.change ([] (house::Settings& v) { v.on = { true, true, false, false }; });
    const auto before = studio.project();
    const auto barLength = 240.0 / 124.0;
    // Plays a bar at a time, and lets the recorder look in between.
    const auto playFor = [&] (double bars)
    {
        for (int i = 0; i < juce::roundToInt (bars * 8.0); ++i)
        {
            run (studio.engine, barLength / 8.0);
            studio.recordBar();
        }
    };
    studio.toggleRecord();
    check (studio.isRecording() && house::lengthOf (studio.settings().song) == 0, "recording starts with an empty track");
    playFor (0.5);
    studio.pressPad (house::leadPart, 1);
    playFor (1.0);
    studio.pressPad (house::drumPart, 3);
    playFor (1.0);
    studio.toggleRecord();
    run (studio.engine, 0.1);
    const auto& song = studio.settings().song;
    check (song[0][0] == 0 && song[0][1] == 0 && song[0][2] == 3 && song[2][0] == -1 && song[2][1] == 1 && song[2][2] == 1 && house::lengthOf (song) == 3,
           "what's played with the pads is in the track, bar by bar");
    check (! studio.isRecording() && studio.playsTrack() && studio.engine.currentBar().number == 0, "and the track is ready to play from the start");
    studio.undo();
    check (studio.project() == before, "one undo brings back what was there");
}

void testWindow()
{
    const Scratch scratch;
    Studio studio (scratch.folders());
    MainComponent window (studio);
    check (window.machine != nullptr && window.machine->part == house::drumPart && studio.project() == house::makeBlank(), "it opens on an empty drum machine");
    window.deck.modes.onChoose (1);
    window.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    window.refresh();
    check (! studio.engine.isPlaying() && window.projects.text.contains ("empty"), "playing an empty track says why there's nothing to hear");
    window.deck.modes.onChoose (0);
    studio.newProject (0);
    window.openMachine ({});
    for (std::size_t p = 0; p < house::numParts; ++p)
        for (int loop = 0; loop < house::numLoops; ++loop)
        {
            window.mixer.strips[p].pads[loop]->onClick();
            window.refresh();
            const auto isLit = window.mixer.strips[p].pads[loop]->state() == Pad::State::on;
            check (isLit == studio.settings().on[p] && studio.settings().loop[p] == loop, "pad " + juce::String (static_cast<int> (p)) + "." + juce::String (loop) + " shows what it does");
        }

    const auto click = [] (juce::Component& c, juce::Point<int> at, bool right, bool drag = false)
    {
        const auto source = juce::Desktop::getInstance().getMainMouseSource();
        const juce::MouseEvent e (source, at.toFloat(), right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, {}, at.toFloat(), {}, 1, drag);
        drag ? c.mouseDrag (e) : c.mouseDown (e);
    };
    window.openMachine (house::drumPart);
    studio.change ([] (house::Settings& s) { house::clear (s, house::drumPart, s.loop[0]); });
    auto& drums = window.machine->grid;
    click (drums, drums.cell (0, 2).getCentre(), false);
    click (drums, drums.cell (0, 6).getCentre(), false, true);
    click (drums, drums.cell (4, 0).getCentre(), true);
    const auto& hits = studio.settings().drumLoops[static_cast<std::size_t> (studio.settings().loop[0])].hits;
    check (std::count (hits[0].begin(), hits[0].end(), house::Hit::normal) == 5 && hits[4][0] == house::Hit::accent, "dragging paints steps, also those it skipped, and right-clicking accents them");

    window.openMachine (house::bassPart);
    studio.change ([] (house::Settings& s) { house::clear (s, house::bassPart, s.loop[1]); });
    auto& bass = window.machine->grid;
    click (bass, bass.cell (7, 0).getCentre(), false);
    click (bass, bass.cell (3, 4).getCentre(), false);
    click (bass, bass.cell (2, 4).getCentre(), false);
    click (bass, bass.cell (8, 4).getCentre(), false);
    click (bass, bass.cell (9, 7).getCentre(), false);
    const auto& line = studio.settings().noteLoops[house::bassPart][static_cast<std::size_t> (studio.settings().loop[1])];
    check (line[0].note == 0 && line[4].note == 5 && line[4].accent && line[7] == house::NoteStep {}, "one note a step, with accents only where there's a note");

    for (const auto synth : { house::bassPart, house::leadPart })
    {
        window.openMachine (synth);
        auto& m = *window.machine;
        m.pages->onChoose (1);
        check (m.panel->isVisible() && ! m.grid.isVisible(), "the sound page takes the place of the steps");
        const auto same = [&studio] { return studio.settings(); };
        for (int i = 0; i < m.panel->waves->buttons.size(); ++i)
        {
            m.panel->waves->onChoose (i);
            window.refresh();
            check (m.panel->waves->buttons[i]->getToggleState(), "wave " + juce::String (i + 1) + " lights up when it's chosen");
        }
        for (auto& section : m.panel->controls)
            for (auto* knob : section)
            {
                const auto old = same();
                knob->setValue (knob->getValue() > 0.5 ? 0.1 : 0.9, juce::sendNotificationSync);
                check (! (same() == old), knob->getTitle() + " does something");
            }
        m.pages->onChoose (0);
        check (! m.panel->isVisible() && m.grid.isVisible(), "and the steps come back");
    }

    const auto part = static_cast<std::size_t> (house::samplerPart);
    studio.change ([part] (house::Settings& s) { s.song = house::Settings::silence(); s.loop[part] = 2; });
    click (window.song, window.song.block (house::samplerPart, 5).getCentre(), false);
    check (studio.settings().song[part][20] == 2 && studio.settings().song[part][23] == 2 && studio.settings().song[part][24] == -1 && studio.settings().song[part][19] == -1, "a click on the track puts in four bars");
    click (window.song, window.song.block (house::samplerPart, 5).getCentre(), false);
    check (house::lengthOf (studio.settings().song) == 0, "and another takes them out");

    window.openMachine ({});
    check (window.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && studio.engine.isPlaying(), "the space bar plays");
    window.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey));
    studio.newProject (0);
    window.exportWav (exporting::wholeTrack);
    window.refresh();
    check (studio.exportProgress().has_value() && ! window.exportButton.isEnabled(), "a WAV is saved while the window goes on, and closing doesn't wait for it");
    window.loadSample ({}, scratch.folder.getChildFile ("nothing.wav"));
    check (studio.project().samplerSound == nullptr, "a sound that isn't there is no problem");
}

/** From a song on the disk to a loop that plays in time, and back to pick another. */
void testCutting()
{
    const Scratch scratch;
    auto project = house::makeTemplate (0);
    project.settings.bpm = 128.0f;
    const auto file = scratch.folder.getChildFile ("song.wav");
    check (exporting::toWav (project, 16, file).wasOk(), "there's a song at 128 BPM");

    Studio studio (scratch.folders());
    MainComponent window (studio);
    const auto open = [&window]
    {
        for (int i = 0; i < 1000 && window.cutter != nullptr && ! window.cutter->isReady(); ++i)
        {
            juce::Thread::sleep (10);
            window.refresh();
        }
        return window.cutter != nullptr && window.cutter->isReady();
    };
    window.loadSample ({}, file);
    check (window.cutter != nullptr && window.machine->part == house::samplerPart && ! window.machine->isVisible(), "a sound for the sampler opens the clip editor");
    const auto start = juce::Time::getMillisecondCounterHiRes();
    const auto isOpen = open();
    check (isOpen, "and the song is there after " + juce::String (juce::Time::getMillisecondCounterHiRes() - start, 0) + " ms");
    auto& cutter = *window.cutter;
    const auto& picked = cutter.choice();
    check (picked.isLoop && std::abs (picked.beats.bpm (44100.0) - 128.0) < 0.05 && picked.count == 8, "with its beats, and two bars picked: " + juce::String (picked.beats.bpm (44100.0), 2) + " BPM");

    // By hand: a click, a drag over five beats, and the handle at the end
    const auto mouse = [] (juce::Component& c, float x, int phase)
    {
        const juce::Point<float> at { x, 100.0f };
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, {}, at, {}, 1, phase > 0);
        phase == 0 ? c.mouseDown (e) : phase == 1 ? c.mouseDrag (e) : c.mouseUp (e);
    };
    const auto inBeat = [&] (std::size_t beat) { return cutter.close.xOf (0.5 * (picked.beats.at[beat] + picked.beats.at[beat + 1])); };
    cutter.pick (4, 8);
    mouse (cutter.close, inBeat (6), 0);
    mouse (cutter.close, inBeat (6), 2);
    check (picked.first == 6 && picked.count == 8, "a click puts the loop there");
    mouse (cutter.close, inBeat (8), 0);
    mouse (cutter.close, inBeat (12), 1);
    mouse (cutter.close, inBeat (12), 2);
    check (picked.first == 8 && picked.count == 5, "dragging picks those beats");
    mouse (cutter.close, cutter.close.xOf (picked.beats.at[13]), 0);
    mouse (cutter.close, cutter.close.xOf (picked.beats.at[16]) + 3.0f, 1);
    mouse (cutter.close, cutter.close.xOf (picked.beats.at[16]) + 3.0f, 2);
    check (picked.first == 8 && picked.count == 8 && cutter.bars.buttons[1]->getToggleState(), "and the handle jumps from line to line");
    mouse (cutter.close, inBeat (0), 0);
    mouse (cutter.close, inBeat (25), 1);
    mouse (cutter.close, inBeat (25), 2);
    check (picked.first == 0 && picked.count == 16, "never more than four bars");
    cutter.bars.onChoose (0);
    check (picked.count == 4, "the length can be chosen as well");
    cutter.later.onClick();
    check (picked.first == 1, "and moved by a beat");
    mouse (cutter.whole, cutter.whole.xOf (picked.beats.at[33]), 0);
    mouse (cutter.whole, cutter.whole.xOf (picked.beats.at[33]), 2);
    check (picked.first == 33, "a click on the whole song goes there");

    const auto was = picked.beats.at[picked.first];
    cutter.halve.onClick();
    check (std::abs (picked.beats.bpm (44100.0) - 64.0) < 0.1 && std::abs (picked.beats.at[picked.first] - was) < 1.0, "half as many beats");
    cutter.divide.onClick();
    check (std::abs (picked.beats.bpm (44100.0) - 128.0) < 0.1 && std::abs (picked.beats.at[picked.first] - was) < 1.0, "and all of them again");
    cutter.nudgeOn.onClick();
    cutter.nudgeBack.onClick();
    check (std::abs (picked.beats.at[picked.first] - was) < 1.0, "a little on, and back");
    cutter.setLoops (false);
    check (! picked.isLoop && ! cutter.bars.isVisible() && cutter.cut() != nullptr && ! cutter.cut()->isLoop(), "or without beats");
    cutter.setLoops (true);
    check (picked.isLoop && std::abs (picked.beats.at[picked.first] - was) < 1.0, "it stays in the same place");

    cutter.bars.onChoose (1);
    cutter.listen (true);
    run (studio.engine, 0.5);
    window.refresh();
    check (studio.engine.previewPlace() > 0.5f, "it can be heard");
    cutter.use();
    check (! studio.engine.isPlaying(), "nothing starts by itself");
    run (studio.engine, 0.1);
    check (studio.engine.previewPlace() < 0.0f, "but listening is over");
    const auto clip = studio.project().samplerSound;
    check (clip != nullptr && clip->numBeats() == 8 && studio.settings().noteLoops[house::samplerPart][0][0].note == 0, "the loop is in the sampler, with a step to play it");
    window.closeCutter(); // as the message loop would
    window.refresh();
    check (window.machine->isVisible() && window.machine->trim.isVisible(), "and can be cut again");

    // Saved and opened
    const auto saved = scratch.folder.getChildFile ("loop.jaquitas");
    house::Project loaded;
    check (projectfile::save (studio.project(), saved).wasOk() && projectfile::load (loaded, saved).wasOk(), "it's saved with the project");
    check (loaded.samplerSound != nullptr && loaded.samplerSound->beats == clip->beats && loaded.samplerSound->onsets.size() == clip->onsets.size() && loaded.samplerSound->left == clip->left, "to the sample");

    window.machine->trim.onClick();
    check (open() && window.cutter->choice().first == 33 && window.cutter->choice().count == 8, "trimming goes on from what was picked");
    window.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    check (window.cutter == nullptr && window.machine->isVisible() && studio.project().samplerSound == clip, "and Esc changes nothing");
    studio.undo();
    window.refresh();
    check (studio.project().samplerSound == nullptr && ! window.machine->trim.isVisible(), "one undo takes the loop out");

    studio.change ([] (house::Settings& s) { s.noteLoops[house::samplerPart][0][5].note = 3; });
    studio.setSamplerSound (clip);
    check (studio.settings().loop[house::samplerPart] == 1 && studio.settings().noteLoops[house::samplerPart][1][0].note == 0, "steps that were there already stay, and the loop gets the next free one");
    studio.undo();

    window.loadSample ({}, writeTone (scratch.folder.getChildFile ("short.wav"), 1, 44100.0, 0.4));
    check (open() && ! window.cutter->choice().isLoop && std::abs (window.cutter->choice().to - 0.4 * 44100.0) < 1.0, "a short sound is taken as it is");
    window.cutter->use();
    check (studio.project().samplerSound != nullptr && ! studio.project().samplerSound->isLoop() && studio.project().samplerSound->left.size() == 17640, "all of it");
    window.loadSample ({}, file);
    window.openMachine (house::bassPart);
    check (window.cutter == nullptr, "going elsewhere while it's loading stops it");
}

/** Counts how many times something is painted. */
struct Counter final : public juce::ImageEffectFilter
{
    int times = 0;
    void applyEffect (juce::Image& image, juce::Graphics& g, float, float) override
    {
        ++times;
        g.drawImageAt (image, 0, 0);
    }
};

/** In a real window, with a knob being turned all the time: first while it's stopped, and then while the track plays.
    It has a process of its own, since the message loop only runs once in each. */
class Smoothness final : private juce::Timer
{
public:
    Smoothness()
    {
        auto content = std::make_unique<MainComponent> (studio);
        window = content.get();
        studio.newProject (0);
        window->openMachine ({});
        view = std::make_unique<ScaledView> (std::move (content));
        view->setBounds (0, 0, MainComponent::width, MainComponent::height);
        view->addToDesktop (0);
        view->setVisible (true);
        screen = std::make_unique<juce::VBlankAttachment> (view.get(), [this] { ++frames; });
        studio.engine.prepare (48000.0);
        startTimer (4);
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

private:
    void timerCallback() override
    {
        const auto time = juce::Time::getMillisecondCounterHiRes();
        for (; last < time; last += 10.0)
            run (studio.engine, 0.01);
        const auto at = time - start;
        auto& knob = *window->mixer.strips[0].knobs[0];
        if (at > 500.0 && ! isCounting) // it has settled
        {
            isCounting = true;
            knob.setComponentEffect (&turned);
            window->mixer.strips[3].knobs[0]->setComponentEffect (&other);
            window->song.setComponentEffect (&song);
            studio.beginChange();
        }
        if (at > 600.0 && playedAt <= 0.0)
        {
            turn (knob);
            // The first turn also changes Undo and the display, and what's between them counts as painted.
            if (at > 1100.0 && ! std::exchange (hasReset, true))
                turned.times = other.times = song.times = frames = 0;
        }
        // A busy machine draws few frames, and one paint of the whole window would then weigh too much. So it goes on until there are enough.
        if (at > 2300.0 && playedAt <= 0.0 && (turned.times >= 30 || at > 20000.0))
        {
            playedAt = at;
            // Windows itself may ask for the whole window once in a while.
            check (turned.times > 10 && 10 * other.times < turned.times && 10 * song.times < turned.times, "turning a knob paints the knob and nothing else: " + juce::String (turned.times) + ", " + juce::String (other.times) + " and " + juce::String (song.times) + " times in " + juce::String (frames) + " frames");
            window->song.setComponentEffect (nullptr);
            studio.setPlaysTrack (true);
            studio.engine.seek (40);
            studio.engine.play();
        }
        if (playedAt > 0.0 && at > playedAt + 200.0)
        {
            turn (knob);
            if (const auto x = window->song.needleX(); std::exchange (needle, x) != x)
                ++moves;
        }
        if (playedAt > 0.0 && at > playedAt + 3400.0)
        {
            stopTimer();
            // Three seconds are a bar and a half, and a bar is six to seven pixels wide.
            check (moves >= 8, "and the needle keeps moving meanwhile: " + juce::String (moves) + " times");
            knob.setComponentEffect (nullptr);
            window->mixer.strips[3].knobs[0]->setComponentEffect (nullptr);
            juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    }

    void turn (Control& knob) { knob.setValue (0.5 + 0.4 * std::sin (0.01 * ++turns), juce::sendNotificationSync); }

    const Scratch scratch;
    Studio studio { scratch.folders() };
    std::unique_ptr<ScaledView> view;
    std::unique_ptr<juce::VBlankAttachment> screen;
    MainComponent* window = nullptr;
    Counter turned, other, song;
    const double start = juce::Time::getMillisecondCounterHiRes();
    double last = start, playedAt = 0.0;
    int turns = 0, moves = 0, needle = 0, frames = 0;
    bool isCounting = false, hasReset = false;
};

void testUpdates()
{
    const juce::String good = R"({"tag_name":"v9.8.7","assets":[{"name":"Jaquitas-9.8.7-windows-x64.zip","size":1000,"digest":"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}]})";
    const auto release = Updater::read (good);
    check (release && release->version == "9.8.7" && release->zipUrl() == "https://github.com/a-krautwald/jaquitas-daw/releases/download/v9.8.7/Jaquitas-9.8.7-windows-x64.zip", "GitHub's answer is understood");
    check (! Updater::read (good.replace ("sha256:", "md5:")) && ! Updater::read (good.replace ("v9.8.7", "latest")) && ! Updater::read ("{}") && ! Updater::read ("nonsense"), "and refused when something's missing");
    check (Updater::isNewer ("0.2.0", "0.1.9") && Updater::isNewer ("0.10.0", "0.9.0") && ! Updater::isNewer ("0.1.0", "0.1.0") && ! Updater::isNewer ("0.0.9", "0.1.0"), "versions are compared by number");

    const Scratch scratch;
    const auto app = scratch.folder.getChildFile ("Jaquitas.exe");
    app.replaceWithText ("the old one");
    juce::MemoryBlock zip;
    {
        juce::ZipFile::Builder builder;
        builder.addEntry (std::make_unique<juce::MemoryInputStream> ("MZ new", 6, false), 6, "Jaquitas.exe", {});
        juce::MemoryOutputStream out (zip, false);
        builder.writeToStream (out, nullptr);
    }
    const auto attempt = [&] (const juce::MemoryBlock& served)
    {
        Updater updater;
        updater.app = app;
        updater.currentVersion = "0.1.0";
        updater.fetch = [&] (const juce::String& url, juce::MemoryBlock& result, juce::int64, const Updater::Progress&)
        {
            if (url == Updater::latestUrl())
            {
                const auto json = R"({"tag_name":"v0.2.0","assets":[{"name":"Jaquitas-0.2.0-windows-x64.zip","size":)" + juce::String (zip.getSize()) + R"(,"digest":"sha256:)" + juce::SHA256 (zip).toHexString() + "\"}]}";
                result.append (json.toRawUTF8(), json.getNumBytesAsUTF8());
            }
            else
                result = served;
            return juce::Result::ok();
        };
        const auto finish = [&updater]
        {
            for (int i = 0; i < 200; ++i)
            {
                if (const auto s = updater.status().state; s != Updater::State::checking && s != Updater::State::downloading)
                    break;
                juce::Thread::sleep (20);
            }
            return updater.status().state;
        };
        updater.check();
        if (finish() != Updater::State::available)
            return Updater::State::idle;
        updater.install();
        return finish();
    };
    auto tampered = zip;
    tampered[10] = static_cast<char> (tampered[10] + 1);
    check (attempt (tampered) == Updater::State::failed && app.loadFileAsString() == "the old one", "a download that isn't what was published is refused");
    check (attempt (zip) == Updater::State::installed && app.loadFileAsString() == "MZ new" && Updater::previousVersionOf (app).loadFileAsString() == "the old one", "and the right one takes the app's place");
}

void testSpeed()
{
    house::Engine engine;
    auto project = house::makeTemplate (0);
    project.settings.on.fill (true);
    engine.set (project);
    engine.prepare (48000.0);
    engine.play();
    const auto start = juce::Time::getMillisecondCounterHiRes();
    run (engine, 20.0);
    const auto share = (juce::Time::getMillisecondCounterHiRes() - start) / 20000.0;
    check (share < 0.25, "playing takes " + juce::String (100.0 * share, 1) + "% of one processor core");
}
} // namespace

/** With "smoothness" it does only that. */
int main (int argc, char* argv[])
{
    const juce::ScopedJuceInitialiser_GUI juce;
    if (argc > 1 && juce::String (argv[1]) == "smoothness")
    {
        const Smoothness test;
        return failures == 0 ? 0 : 1;
    }
    testProjectFiles();
    testExport();
    testStudio();
    testRecording();
    testWindow();
    testCutting();
    testUpdates();
    testSpeed();
    std::cout << (failures == 0 ? juce::String ("all passed") : juce::String (failures) + " failed") << std::endl;
    return failures == 0 ? 0 : 1;
}
