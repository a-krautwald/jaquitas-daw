#include "Studio.h"

#include "Export.h"
#include "ProjectFile.h"

using namespace house;

namespace
{
constexpr std::size_t mostUndos = 200;

/** Says which file the last session belongs to. */
juce::File noteOf (const juce::File& session) { return session.withFileExtension (".json"); }

struct Session
{
    Project project;
    juce::File file;
    bool isSaved = false, carriesOn = false;
};

void write (const Session& s, const juce::File& to)
{
    if (projectfile::save (s.project, to).failed())
        return;
    auto* note = new juce::DynamicObject();
    note->setProperty ("file", s.file.getFullPathName());
    note->setProperty ("unsaved", ! s.isSaved);
    note->setProperty ("carriesOn", s.carriesOn);
    noteOf (to).replaceWithText (juce::JSON::toString (juce::var (note)));
}

juce::Result read (Session& s, const juce::File& from)
{
    if (const auto result = projectfile::load (s.project, from); result.failed())
        return result;
    const auto note = juce::JSON::parse (noteOf (from));
    const auto path = note["file"].toString();
    if (juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
        s.file = juce::File (path);
    s.isSaved = note["unsaved"].isBool() && ! static_cast<bool> (note["unsaved"]);
    s.carriesOn = note["carriesOn"].isBool() && static_cast<bool> (note["carriesOn"]);
    return juce::Result::ok();
}
} // namespace

Studio::Folders Studio::Folders::usual()
{
    using File = juce::File;
    return { File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Jaquitas"),
             File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Jaquitas"),
             File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Jaquitas").getChildFile ("Last session" + projectfile::extension) };
}

class Studio::Exporter final : private juce::Thread
{
public:
    Exporter (Project p, int b, juce::File f, std::function<void (Exported)> d)
        : Thread ("Export"), project (std::move (p)), bars (b), file (std::move (f)), done (std::move (d))
    {
        startThread();
    }
    ~Exporter() override { stopThread (-1); } // it looks whether it should stop all the time

    bool isBusy() const    { return ! finished; }
    float progress() const { return position; }

private:
    void run() override
    {
        const auto result = exporting::toWav (project, bars, file, [this] (float p)
        {
            position = p;
            return ! threadShouldExit();
        });
        finished = true;
        if (! threadShouldExit())
            juce::MessageManager::callAsync ([call = done, exported = Exported { result, file }] { call (exported); });
    }

    const Project project;
    const int bars;
    const juce::File file;
    const std::function<void (Exported)> done;
    std::atomic<float> position { 0.0f };
    std::atomic<bool> finished { false };
};

//==============================================================================
Studio::Studio (Folders f) : folders (std::move (f))
{
    // Set aside, so that this session can't write over it.
    const auto& last = folders.lastSession;
    if (last.existsAsFile() && last.moveFileTo (previousSession()))
    {
        noteOf (previousSession()).deleteFile();
        noteOf (last).moveFileTo (noteOf (previousSession()));
        if (Session s; read (s, previousSession()).wasOk() && s.carriesOn)
            openLastSession();
    }
    engine.set (current);
}

Studio::~Studio()
{
    if (recording)
        finishRecording();
    if (isTimerRunning (session))
        keepSession();
    while (background.getNumJobs() > 0) // this closes the app, so now it does wait
        juce::Thread::sleep (2);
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

void Studio::setSamplerSound (SamplePtr sound)
{
    if (sound == nullptr)
        return;
    beginChange();
    // Steps that were made for another kind of sound would only play bits of it, so it gets a loop of the sampler to itself if there's an empty one.
    if (sound->isLoop() && (current.samplerSound == nullptr || ! current.samplerSound->isLoop()))
    {
        auto& s = current.settings;
        const auto isEmpty = [&s] (int loop)
        {
            const auto& steps = s.noteLoops[samplerPart][static_cast<std::size_t> (loop)];
            return std::all_of (steps.begin(), steps.end(), [] (const NoteStep& n) { return n.note < 0; });
        };
        auto chosen = s.loop[samplerPart];
        for (int loop = 0; loop < numLoops && ! isEmpty (chosen); ++loop)
            if (isEmpty (loop))
                chosen = loop;
        if (isEmpty (chosen))
        {
            s.loop[samplerPart] = chosen;
            s.noteLoops[samplerPart][static_cast<std::size_t> (chosen)][0].note = 0;
            s.sampler.chops = false;
            s.on[samplerPart] = true;
        }
    }
    current.samplerSound = std::move (sound);
    changed();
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
void Studio::begin (const Project& project, const juce::File& file)
{
    if (recording)
        finishRecording();
    current = saved = project;
    projectFile = file;
    title = "My track";
    done.clear();
    engine.stop();
    engine.seek (0);
    changed();
}

void Studio::newProject (std::optional<int> sample)
{
    begin (sample ? makeTemplate (*sample) : makeBlank(), {});
    if (sample)
        title = templates[static_cast<std::size_t> (*sample)].name;
}

juce::Result Studio::open (const juce::File& file)
{
    Project loaded;
    const auto result = projectfile::load (loaded, file);
    if (result.wasOk())
        begin (loaded, file);
    return result;
}

juce::Result Studio::openLastSession()
{
    Session last;
    const auto result = read (last, previousSession());
    if (result.wasOk())
    {
        begin (last.project, last.file);
        if (! last.isSaved)
            saved = makeBlank(); // so that it counts as something to save
    }
    return result;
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

void Studio::exportWav (int bars, std::function<void (Exported)> whenDone)
{
    if (! exportProgress())
        exporter = std::make_unique<Exporter> (current, bars, exporting::nextFile (folders.exports, name()), std::move (whenDone));
}

std::optional<float> Studio::exportProgress() const
{
    if (exporter != nullptr && exporter->isBusy())
        return exporter->progress();
    return {};
}

//==============================================================================
void Studio::keepSession (bool shouldCarryOn)
{
    stopTimer (session);
    background.addJob ([s = Session { current, projectFile, ! hasUnsavedChanges(), shouldCarryOn }, to = folders.lastSession]
    {
        if (s.project == makeBlank() && s.file == juce::File()) // there's nothing to come back to
        {
            to.deleteFile();
            noteOf (to).deleteFile();
        }
        else
            write (s, to);
    });
}
