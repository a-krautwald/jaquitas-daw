#include "Export.h"

#include "engine/Engine.h"

namespace exporting
{
juce::File nextFile (const juce::File& folder, const juce::String& projectName, juce::Time now)
{
    const auto name = juce::File::createLegalFileName (projectName).trim() + now.formatted ("_%d%m%y");
    auto file = folder.getChildFile (name + ".wav");
    for (int revision = 2; file.exists(); ++revision)
        file = folder.getChildFile (name + "_rev" + juce::String (revision) + ".wav");
    return file;
}

juce::Result toWav (const house::Project& project, int bars, const juce::File& file, const Progress& progress)
{
    const auto isTrack = bars == wholeTrack;
    if (isTrack)
        bars = house::lengthOf (project.settings.song);
    if (bars == 0)
        return juce::Result::fail ("The track is empty. Put some loops in it first.");

    const auto failed = juce::Result::fail ("Couldn't write to " + file.getParentDirectory().getFullPathName() + ". Is the disk full?");
    if (file.getParentDirectory().createDirectory().failed())
        return failed;

    house::Engine engine;
    engine.set (project);
    engine.prepare (sampleRate);
    engine.setMode (isTrack ? house::Engine::Mode::song : house::Engine::Mode::loop);
    engine.play();

    const juce::TemporaryFile temporary (file);
    {
        auto stream = std::make_unique<juce::FileOutputStream> (temporary.getFile());
        if (! stream->openedOk())
            return failed;
        auto* const status = stream.get();
        std::unique_ptr<juce::OutputStream> out = std::move (stream);
        const auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions {}
                                                                             .withSampleRate (sampleRate)
                                                                             .withNumChannels (2)
                                                                             .withBitsPerSample (bitsPerSample));
        if (writer == nullptr)
            return failed;

        constexpr int block = 512;
        juce::AudioBuffer<float> buffer (2, block);
        const auto write = [&] (int start, int count) { return count <= 0 || writer->writeFromAudioSampleBuffer (buffer, start, count); };
        // The engine looks a moment ahead, which would leave a moment of silence before the first beat.
        auto skip = engine.latency();
        auto left = static_cast<juce::int64> (std::llround (bars * 240.0 / static_cast<double> (project.settings.bpm) * sampleRate));
        const auto total = left;
        while (left > 0)
        {
            if (progress && ! progress (1.0f - static_cast<float> (left) / static_cast<float> (total)))
                return juce::Result::fail ("Saving was stopped.");
            const auto count = static_cast<int> (juce::jmin<juce::int64> (block, left));
            engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), count);
            left -= count;
            const auto skipped = juce::jmin (skip, count);
            skip -= skipped;
            if (! write (skipped, count - skipped))
                return failed;
        }

        // What was already sounding rings out, as long as it can be heard.
        engine.finish();
        for (int quiet = 0, blocks = 0; quiet < 20 && blocks < 2000; ++blocks)
        {
            engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), block);
            quiet = buffer.getMagnitude (0, block) < 1.0e-4f ? quiet + 1 : 0;
            if (! write (0, block))
                return failed;
        }
        if (! writer->flush() || status->getStatus().failed())
            return failed;
    }
    return temporary.overwriteTargetFileWithTemporary() ? juce::Result::ok() : failed;
}
} // namespace exporting
