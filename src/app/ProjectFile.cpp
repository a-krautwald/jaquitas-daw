#include "ProjectFile.h"

#include "engine/Beats.h"

namespace projectfile
{
using namespace house;

namespace
{
constexpr int currentFormat = 3; // 2 added the sound page of the synths, and the pitch of the kit. 3 added loops in the sampler
constexpr int formatWithoutLoops = 2; // for projects that have none, so that the version before can still open them
constexpr juce::int64 longestLoop = 60 * 192000; // samples, for four slow bars with room to spare
constexpr juce::int64 largestText = 4 << 20, largestWav = 256 << 20;
const std::array<const char*, numDrums> drumIds { "kick", "clap", "snare", "closedHat", "openHat", "percussion" };
const std::array<const char*, numParts> partIds { "drums", "bass", "lead", "sampler" };
const std::array<const char*, numKits> kitIds { "707", "808", "909" };
const std::array<const char*, BassSound::numWaves> waveIds { "deep", "acid", "square", "triangle" };
const std::array<const char*, LeadSound::numWaves> leadIds { "stab", "organ", "keys", "square", "triangle" };
const juce::String samplerWav { "samples/sampler.wav" };

juce::String wavName (std::size_t drum) { return juce::String ("samples/") + drumIds[drum] + ".wav"; }

juce::var object (std::initializer_list<std::pair<const char*, juce::var>> values)
{
    auto* o = new juce::DynamicObject();
    for (const auto& [name, value] : values)
        o->setProperty (name, value);
    return o;
}

/** Each step is a character, which keeps the file readable. */
juce::String write (const std::array<Hit, numSteps>& hits)
{
    juce::String text;
    for (const auto h : hits)
        text << (h == Hit::accent ? "X" : h == Hit::normal ? "x" : ".");
    return text;
}

juce::String write (const NoteLoop& loop, bool marks)
{
    juce::String text;
    for (const auto& s : loop)
        if (marks)
            text << (s.accent && s.slide ? "b" : s.accent ? "a" : s.slide ? "s" : ".");
        else
            text << (s.note < 0 ? juce::String (".") : juce::String (static_cast<int> (s.note)));
    return text;
}

juce::String nameOf (const Sample& sample) { return juce::String (juce::CharPointer_UTF8 (sample.name.c_str())); }

/** One character for each bar. */
juce::String write (const std::array<std::int8_t, numBars>& bars)
{
    juce::String text;
    for (const auto loop : bars)
        text << (loop < 0 ? juce::String (".") : juce::String (static_cast<int> (loop)));
    return text.trimCharactersAtEnd (".");
}

/** What the two synths have in common, by the names in the file. */
template <typename Sound, typename Use>
void forShared (Sound& s, Use&& use)
{
    use ("length", s.length);
    use ("squelch", s.squelch);
    use ("fat", s.fat);
    use ("sweep", s.sweep);
    use ("attack", s.attack);
    use ("sustain", s.sustain);
    use ("release", s.release);
    use ("drive", s.drive);
    use ("chorus", s.chorus);
}

template <typename Sound>
void writeShared (juce::DynamicObject& to, const Sound& s)
{
    forShared (s, [&to] (const char* name, float value) { to.setProperty (name, value); });
    to.setProperty ("octave", s.octave);
}

juce::var write (const Project& project)
{
    const auto& s = project.settings;
    juce::Array<juce::var> drumLoops;
    for (std::size_t loop = 0; loop < s.drumLoops.size(); ++loop)
    {
        auto* rows = new juce::DynamicObject();
        for (std::size_t d = 0; d < drumIds.size(); ++d)
            rows->setProperty (drumIds[d], write (s.drumLoops[loop].hits[d]));
        drumLoops.add (rows);
    }

    auto* sounds = new juce::DynamicObject();
    for (std::size_t d = 0; d < drumIds.size(); ++d)
    {
        const auto& sound = s.drums[d];
        const auto entry = object ({ { "level", sound.level }, { "tune", sound.tune }, { "length", sound.length } });
        if (project.samples[d] != nullptr)
            entry.getDynamicObject()->setProperty ("sample", nameOf (*project.samples[d]));
        sounds->setProperty (drumIds[d], entry);
    }

    const auto bass = object ({ { "wave", waveIds[static_cast<std::size_t> (s.bass.wave)] }, { "brightness", s.bass.brightness }, { "bite", s.bass.bite }, { "sub", s.bass.sub } });
    writeShared (*bass.getDynamicObject(), s.bass);
    const auto lead = object ({ { "wave", leadIds[static_cast<std::size_t> (s.lead.wave)] }, { "chords", s.lead.chords }, { "tone", s.lead.tone }, { "bite", s.lead.bite } });
    writeShared (*lead.getDynamicObject(), s.lead);

    auto* parts = new juce::DynamicObject();
    for (std::size_t p = 0; p < partIds.size(); ++p)
    {
        const auto& c = s.channels[p];
        const auto part = object ({ { "on", s.on[p] }, { "loop", s.loop[p] }, { "level", c.level }, { "high", c.high }, { "mid", c.mid }, { "low", c.low },
                                    { "filter", c.filter }, { "echo", c.echo }, { "room", c.room }, { "song", write (s.song[p]) } });
        if (p != drumPart)
        {
            juce::Array<juce::var> loops;
            for (const auto& loop : s.noteLoops[p])
                loops.add (object ({ { "notes", write (loop, false) }, { "marks", write (loop, true) } }));
            part.getDynamicObject()->setProperty ("loops", loops);
        }
        parts->setProperty (partIds[p], part);
    }

    const auto sampler = object ({ { "chops", s.sampler.chops }, { "pitch", s.sampler.pitch }, { "start", s.sampler.start }, { "length", s.sampler.length } });
    if (project.samplerSound != nullptr)
        sampler.getDynamicObject()->setProperty ("sample", nameOf (*project.samplerSound));
    const auto hasLoop = project.samplerSound != nullptr && project.samplerSound->isLoop();
    if (hasLoop)
    {
        juce::Array<juce::var> beats;
        for (const auto b : project.samplerSound->beats)
            beats.add (b);
        sampler.getDynamicObject()->setProperty ("beats", beats);
    }

    return object ({ { "format", hasLoop ? currentFormat : formatWithoutLoops },
                     { "app", JUCE_APPLICATION_VERSION_STRING },
                     { "bpm", s.bpm }, { "swing", s.swing }, { "pump", s.pump }, { "volume", s.volume },
                     { "parts", parts },
                     { "kit", kitIds[static_cast<std::size_t> (s.kit)] },
                     { "drumPitch", s.drumPitch }, { "drums", sounds }, { "drumLoops", drumLoops },
                     { "bass", bass }, { "lead", lead },
                     { "sampler", sampler } });
}

//==============================================================================
/** JUCE's own way in crashes when it isn't a list, or a shorter one. */
juce::var itemOf (const juce::var& list, int index)
{
    const auto* items = list.getArray();
    return items != nullptr ? (*items)[index] : juce::var();
}

/** Anything missing or strange keeps the value it has, so a damaged file can't do harm. */
void read (float& value, const juce::var& from, const char* name, float lowest = 0.0f, float highest = 1.0f)
{
    const auto& v = from[name];
    if (v.isDouble() || v.isInt() || v.isInt64())
        if (const auto x = static_cast<float> (static_cast<double> (v)); std::isfinite (x))
            value = juce::jlimit (lowest, highest, x);
}

template <std::size_t N>
void read (int& value, const juce::var& from, const char* name, const std::array<const char*, N>& ids)
{
    for (std::size_t i = 0; i < N; ++i)
        if (from[name].toString() == ids[i])
            value = static_cast<int> (i);
}

template <typename Sound>
void readShared (Sound& s, const juce::var& from)
{
    forShared (s, [&from] (const char* name, float& value) { read (value, from, name); });
    if (from["octave"].isInt())
        s.octave = juce::jlimit (-1, 1, static_cast<int> (from["octave"]));
}

void read (Settings& s, const juce::var& from)
{
    read (s.bpm, from, "bpm", Settings::slowest, Settings::fastest);
    read (s.swing, from, "swing");
    read (s.pump, from, "pump");
    read (s.volume, from, "volume");
    read (s.kit, from, "kit", kitIds);
    read (s.drumPitch, from, "drumPitch");

    for (std::size_t p = 0; p < partIds.size(); ++p)
    {
        const auto& part = from["parts"][partIds[p]];
        auto& c = s.channels[p];
        if (part["on"].isBool())
            s.on[p] = part["on"];
        if (part["loop"].isInt())
            s.loop[p] = juce::jlimit (0, numLoops - 1, static_cast<int> (part["loop"]));
        read (c.level, part, "level");
        read (c.high, part, "high");
        read (c.mid, part, "mid");
        read (c.low, part, "low");
        read (c.filter, part, "filter");
        read (c.echo, part, "echo");
        read (c.room, part, "room");

        const auto song = part["song"].toString();
        for (int bar = 0; bar < juce::jmin (numBars, song.length()); ++bar)
            if (const auto loop = static_cast<int> (song[bar]) - '0'; loop >= 0 && loop < numLoops)
                s.song[p][static_cast<std::size_t> (bar)] = static_cast<std::int8_t> (loop);

        for (int loop = 0; loop < numLoops; ++loop)
        {
            const auto notes = itemOf (part["loops"], loop)["notes"].toString(), marks = itemOf (part["loops"], loop)["marks"].toString();
            for (int step = 0; step < juce::jmin (numSteps, notes.length()); ++step)
            {
                const auto note = static_cast<int> (notes[step]) - '0';
                const auto mark = step < marks.length() ? marks[step] : '.';
                if (note >= 0 && note < numNotes)
                    s.noteLoops[p][static_cast<std::size_t> (loop)][static_cast<std::size_t> (step)] = { static_cast<std::int8_t> (note), mark == 'a' || mark == 'b', mark == 's' || mark == 'b' };
            }
        }
    }

    for (std::size_t d = 0; d < drumIds.size(); ++d)
    {
        const auto& sound = from["drums"][drumIds[d]];
        read (s.drums[d].level, sound, "level");
        read (s.drums[d].tune, sound, "tune");
        read (s.drums[d].length, sound, "length");
    }

    const auto& bass = from["bass"];
    read (s.bass.wave, bass, "wave", waveIds);
    read (s.bass.brightness, bass, "brightness");
    read (s.bass.bite, bass, "bite");
    read (s.bass.sub, bass, "sub");
    readShared (s.bass, bass);

    const auto& lead = from["lead"];
    read (s.lead.wave, lead, "wave", leadIds);
    read (s.lead.tone, lead, "tone");
    read (s.lead.bite, lead, "bite");
    readShared (s.lead, lead);
    if (lead["chords"].isBool())
        s.lead.chords = lead["chords"];

    const auto& sampler = from["sampler"];
    read (s.sampler.pitch, sampler, "pitch");
    read (s.sampler.start, sampler, "start");
    read (s.sampler.length, sampler, "length");
    if (sampler["chops"].isBool())
        s.sampler.chops = sampler["chops"];

    for (int loop = 0; loop < numLoops; ++loop)
    {
        const auto index = static_cast<std::size_t> (loop);
        for (std::size_t d = 0; d < drumIds.size(); ++d)
        {
            const auto text = itemOf (from["drumLoops"], loop)[drumIds[d]].toString();
            for (int step = 0; step < juce::jmin (numSteps, text.length()); ++step)
                s.drumLoops[index].hits[d][static_cast<std::size_t> (step)] = text[step] == 'X' ? Hit::accent : text[step] == 'x' ? Hit::normal : Hit::off;
        }
    }
}

//==============================================================================
juce::MemoryBlock wavOf (const Sample& sample)
{
    juce::MemoryBlock block;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
    const auto channels = sample.right.empty() ? 1 : 2;
    if (const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions {}
                                                                                .withSampleRate (sample.rate)
                                                                                .withNumChannels (channels)
                                                                                .withBitsPerSample (32)
                                                                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)))
    {
        const float* data[] = { sample.left.data(), sample.right.data() };
        writer->writeFromFloatArrays (data, channels, static_cast<int> (sample.left.size()));
    }
    return block;
}

juce::Result readSample (SamplePtr& result, std::unique_ptr<juce::AudioFormatReader> reader, const juce::String& name, juce::int64 longest = 0, const std::function<bool (float)>& working = {},
                         std::vector<double> beats = {})
{
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0 || ! (reader->sampleRate >= 1000.0 && reader->sampleRate <= 768000.0))
        return juce::Result::fail ("Couldn't read " + name + ". Try a WAV or MP3 file.");

    const auto length = static_cast<int> (juce::jmin (reader->lengthInSamples, longest > 0 ? longest : static_cast<juce::int64> (longestSample * reader->sampleRate)));
    auto sample = std::make_shared<Sample>();
    sample->name = name.toStdString();
    sample->rate = reader->sampleRate;
    sample->left.resize (static_cast<std::size_t> (length));
    if (reader->numChannels > 1)
        sample->right.resize (static_cast<std::size_t> (length));
    constexpr int block = 1 << 19;
    for (int done = 0; done < length; done += block)
    {
        if (working && ! working (static_cast<float> (done) / static_cast<float> (length)))
            return juce::Result::fail ("Loading was stopped.");
        float* const sides[] = { sample->left.data() + done, sample->right.empty() ? nullptr : sample->right.data() + done };
        if (! reader->read (sides, sample->right.empty() ? 1 : 2, done, juce::jmin (block, length - done)))
            return juce::Result::fail ("Couldn't read all of " + name + ".");
    }
    for (auto* side : { &sample->left, &sample->right })
        for (auto& x : *side)
            x = std::isfinite (x) ? juce::jlimit (-4.0f, 4.0f, x) : 0.0f;
    if (! beats.empty() && ! makeLoop (*sample, std::move (beats)))
        return juce::Result::fail ("The beats of " + name + " are damaged.");
    result = sample;
    return juce::Result::ok();
}
} // namespace

//==============================================================================
juce::Result save (const Project& project, const juce::File& file)
{
    const auto failed = juce::Result::fail ("Couldn't save to " + file.getFullPathName());
    if (file.getParentDirectory().createDirectory().failed())
        return failed;

    juce::ZipFile::Builder zip;
    const auto now = juce::Time::getCurrentTime();
    // Sounds hardly get any smaller, and squeezing them would hold up the window each time the session is kept.
    const auto add = [&] (const juce::MemoryBlock& data, const juce::String& name)
    { zip.addEntry (std::make_unique<juce::MemoryInputStream> (data, true), name.endsWith (".wav") ? 0 : 6, name, now); };
    const auto json = juce::JSON::toString (write (project));
    add ({ json.toRawUTF8(), json.getNumBytesAsUTF8() }, "project.json");
    const auto addSample = [&add] (const SamplePtr& sample, const juce::String& name)
    {
        if (sample == nullptr)
            return true;
        const auto wav = wavOf (*sample);
        add (wav, name);
        return ! wav.isEmpty();
    };
    for (std::size_t d = 0; d < project.samples.size(); ++d)
        if (! addSample (project.samples[d], wavName (d)))
            return failed;
    if (! addSample (project.samplerSound, samplerWav))
        return failed;

    const juce::TemporaryFile temporary (file);
    {
        juce::FileOutputStream out (temporary.getFile());
        if (! out.openedOk() || ! zip.writeToStream (out, nullptr))
            return failed;
        out.flush();
        if (out.getStatus().failed())
            return failed;
    }
    return temporary.overwriteTargetFileWithTemporary() ? juce::Result::ok() : failed;
}

juce::Result load (Project& project, const juce::File& file)
{
    if (! file.existsAsFile())
        return juce::Result::fail (file.getFileName() + " isn't there any more.");
    const auto damaged = juce::Result::fail (file.getFileName() + " isn't a project, or it's damaged.");
    juce::ZipFile zip (file);
    const auto index = zip.getIndexOfFileName ("project.json");
    if (index < 0 || zip.getEntry (index)->uncompressedSize > largestText)
        return damaged;
    const std::unique_ptr<juce::InputStream> stream { zip.createStreamForEntry (index) };
    if (stream == nullptr)
        return damaged;
    juce::MemoryBlock text;
    stream->readIntoMemoryBlock (text, static_cast<std::make_signed_t<std::size_t>> (largestText));
    const auto json = juce::JSON::parse (text.toString());
    if (! json["format"].isInt() || static_cast<int> (json["format"]) < 1)
        return damaged;
    if (static_cast<int> (json["format"]) > currentFormat)
        return juce::Result::fail (file.getFileName() + " was made with a newer version of Jaquitas. Update the app to open it.");

    Project loaded;
    read (loaded.settings, json);
    const auto readInto = [&zip] (SamplePtr& sample, const juce::var& name, const juce::String& wavFile, juce::int64 longest = 0, std::vector<double> beats = {})
    {
        if (! name.isString())
            return true;
        const auto entry = zip.getIndexOfFileName (wavFile);
        const std::unique_ptr<juce::InputStream> wav { entry >= 0 ? zip.createStreamForEntry (entry) : nullptr };
        if (wav == nullptr || zip.getEntry (entry)->uncompressedSize > largestWav)
            return false;
        juce::MemoryBlock data;
        wav->readIntoMemoryBlock (data, static_cast<std::make_signed_t<std::size_t>> (largestWav));
        std::unique_ptr<juce::AudioFormatReader> reader { juce::WavAudioFormat().createReaderFor (new juce::MemoryInputStream (data, true), true) };
        return readSample (sample, std::move (reader), name.toString(), longest, {}, std::move (beats)).wasOk();
    };
    for (std::size_t d = 0; d < loaded.samples.size(); ++d)
        if (! readInto (loaded.samples[d], json["drums"][drumIds[d]]["sample"], wavName (d)))
            return damaged;
    std::vector<double> beats;
    if (const auto* list = json["sampler"]["beats"].getArray())
        for (const auto& b : *list)
            beats.push_back (b.isDouble() || b.isInt() || b.isInt64() ? static_cast<double> (b) : -1.0); // which makes no sense, so it's refused
    if (! readInto (loaded.samplerSound, json["sampler"]["sample"], samplerWav, beats.empty() ? 0 : longestLoop, beats))
        return damaged;
    project = loaded;
    return juce::Result::ok();
}

juce::Result loadSample (SamplePtr& sample, const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return readSample (sample, std::unique_ptr<juce::AudioFormatReader> { formats.createReaderFor (file) }, file.getFileName());
}

juce::Result loadSong (SamplePtr& song, const juce::File& file, const std::function<bool (float)>& working)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return readSample (song, std::unique_ptr<juce::AudioFormatReader> { formats.createReaderFor (file) }, file.getFileName(), longestSong, working);
}
} // namespace projectfile
