#include "Studio.h"

#include "Export.h"
#include "ProjectFile.h"

using namespace house;

namespace
{
constexpr std::size_t mostUndos = 200;

/** Says which file the last session belongs to. */
juce::File noteOf (const juce::File& session) { return session.withFileExtension (".json"); }
} // namespace

Studio::Folders Studio::Folders::usual()
{
    using File = juce::File;
    return { File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Jaquitas"),
             File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Jaquitas"),
             File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Jaquitas").getChildFile ("Last session" + projectfile::extension) };
}

Studio::Studio (Folders f) : folders (std::move (f))
{
    restoreSession();
    engine.set (current);
}

Studio::~Studio()
{
    if (recording)
        finishRecording();
    keepSession();
}

void Studio::timerCallback (int timer)
{
    if (timer == session)
        keepSession();
    else
        recordBar();
}

//==============================================================================
void Studio::beginChange()
{
    if (recording || (! done.empty() && done.back() == current))
        return;
    done.push_back (current);
    if (done.size() > mostUndos)
        done.erase (done.begin());
}

void Studio::change (const std::function<void (Settings&)>& how)
{
    how (current.settings);
    changed();
}

void Studio::changed()
{
    undone.clear();
    engine.set (current);
    startTimer (session, 2000);
    sendChangeMessage();
}

bool Studio::canUndo() const
{
    // A change may have been begun without anything coming of it.
    return ! recording && std::any_of (done.begin(), done.end(), [this] (const Project& p) { return ! (p == current); });
}

void Studio::undo()
{
    if (recording)
        return;
    while (! done.empty() && done.back() == current)
        done.pop_back();
    if (done.empty())
        return;
    auto later = std::move (undone);
    later.push_back (current);
    current = done.back();
    done.pop_back();
    changed();
    undone = std::move (later);
}

void Studio::redo()
{
    if (! canRedo())
        return;
    auto later = std::move (undone);
    done.push_back (current);
    current = later.back();
    later.pop_back();
    changed();
    undone = std::move (later);
}

void Studio::pressPad (Part part, int loop)
{
    beginChange();
    change ([part, loop] (Settings& s)
    {
        s.on[part] = ! (s.on[part] && s.loop[part] == loop);
        s.loop[part] = loop;
    });
}

void Studio::setBlock (Part part, int block, int loop)
{
    change ([=] (Settings& s)
    {
        for (int bar = block * barsInBlock; bar < juce::jmin (numBars, (block + 1) * barsInBlock); ++bar)
            s.song[part][static_cast<std::size_t> (bar)] = static_cast<std::int8_t> (loop);
    });
}

void Studio::setSample (SamplePtr& target, SamplePtr sample)
{
    beginChange();
    target = std::move (sample);
    changed();
}

juce::Result Studio::loadSample (Drum drum, const juce::File& source)
{
    SamplePtr sample;
    const auto loaded = projectfile::loadSample (sample, source);
    if (loaded.wasOk())
        setSample (current.samples[static_cast<std::size_t> (drum)], sample);
    return loaded;
}

juce::Result Studio::loadSamplerSound (const juce::File& source)
{
    SamplePtr sample;
    const auto loaded = projectfile::loadSample (sample, source);
    if (loaded.wasOk())
        setSample (current.samplerSound, sample);
    return loaded;
}

void Studio::removeSample (Drum drum) { setSample (current.samples[static_cast<std::size_t> (drum)], nullptr); }
void Studio::removeSamplerSound()     { setSample (current.samplerSound, nullptr); }

//==============================================================================
void Studio::togglePlay()
{
    if (recording)
        return finishRecording();
    if (engine.isPlaying())
        engine.stop();
    else
        engine.play();
    sendChangeMessage();
}

void Studio::cue()
{
    if (! recording)
        engine.seek (0);
}

void Studio::setPlaysTrack (bool shouldPlayTrack)
{
    if (recording)
        finishRecording();
    tracks = shouldPlayTrack;
    engine.setMode (tracks ? Engine::Mode::song : Engine::Mode::loop);
    sendChangeMessage();
}

void Studio::toggleRecord()
{
    if (recording)
        return finishRecording();

    // What comes after this point makes way for what's about to be played.
    beginChange();
    const auto from = static_cast<std::ptrdiff_t> (engine.currentBar().number);
    change ([from] (Settings& s)
    {
        for (auto& part : s.song)
            std::fill (part.begin() + from, part.end(), static_cast<std::int8_t> (-1));
    });
    recording = true;
    recorded.number = -1;
    engine.setMode (Engine::Mode::record);
    engine.play();
    startTimer (recorder, 30);
    sendChangeMessage();
}

void Studio::recordBar()
{
    const auto bar = engine.currentBar();
    if (engine.currentStep() >= 0 && engine.mode() == Engine::Mode::record && ! (bar == recorded))
    {
        recorded = bar;
        change ([&bar] (Settings& s)
        {
            for (std::size_t part = 0; part < s.song.size(); ++part)
                s.song[part][static_cast<std::size_t> (bar.number)] = bar.loops[part];
        });
    }
    if (! engine.isPlaying())
        finishRecording(); // it came to the end of the space for a track
}

void Studio::finishRecording()
{
    recording = false;
    stopTimer (recorder);
    engine.stop();
    engine.seek (0);
    tracks = true;
    engine.setMode (Engine::Mode::song);
    sendChangeMessage();
}

//==============================================================================
void Studio::newProject (int index)
{
    if (recording)
        finishRecording();
    current = saved = makeTemplate (index);
    projectFile = juce::File();
    done.clear();
    engine.stop();
    engine.seek (0);
    changed();
}

juce::Result Studio::open (const juce::File& file)
{
    Project loaded;
    if (const auto result = projectfile::load (loaded, file); result.failed())
        return result;
    if (recording)
        finishRecording();
    current = saved = loaded;
    projectFile = file;
    done.clear();
    engine.stop();
    engine.seek (0);
    changed();
    return juce::Result::ok();
}

juce::Result Studio::saveAs (const juce::File& file)
{
    const auto target = file.withFileExtension (projectfile::extension);
    if (const auto result = projectfile::save (current, target); result.failed())
        return result;
    projectFile = target;
    saved = current;
    keepSession();
    sendChangeMessage();
    return juce::Result::ok();
}

Studio::Exported Studio::exportWav (int bars)
{
    const auto file = exporting::nextFile (folders.exports, name());
    return { exporting::toWav (current, bars, file), file };
}

//==============================================================================
void Studio::keepSession()
{
    stopTimer (session);
    if (projectfile::save (current, folders.lastSession).failed())
        return;
    auto* note = new juce::DynamicObject();
    note->setProperty ("file", projectFile.getFullPathName());
    note->setProperty ("unsaved", hasUnsavedChanges());
    noteOf (folders.lastSession).replaceWithText (juce::JSON::toString (juce::var (note)));
}

void Studio::restoreSession()
{
    Project last;
    if (projectfile::load (last, folders.lastSession).failed())
        return;
    current = last;
    const auto note = juce::JSON::parse (noteOf (folders.lastSession));
    const auto path = note["file"].toString();
    if (juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
        projectFile = juce::File (path);
    if (note["unsaved"].isBool() && ! static_cast<bool> (note["unsaved"]))
        saved = current;
}
