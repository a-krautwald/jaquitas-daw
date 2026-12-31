#include "app/Export.h"
#include "app/MainComponent.h"

#include <iostream>

/** Usage: ui_snapshot <folder> [scale]. Draws every view to a PNG, with a track playing. */
int main (int argc, char* argv[])
{
    if (argc < 2)
        return 1;
    const juce::ScopedJuceInitialiser_GUI juce;
    const auto work = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("jaquitas snapshot", "");
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    folder.createDirectory();
    const auto scale = argc > 2 ? juce::String (argv[2]).getFloatValue() : 1.0f;
    auto ok = true;
    {
        Studio studio ({ work, work, work.getChildFile ("session.jaquitas") });
        MainComponent window (studio);
        const auto draw = [&] (const juce::String& name)
        {
            for (int i = 0; i < 4; ++i)
                window.refresh();
            const auto file = folder.getChildFile (name + ".png");
            file.deleteFile();
            juce::FileOutputStream stream (file);
            ok = juce::PNGImageFormat().writeImageToStream (window.createComponentSnapshot (window.getLocalBounds(), true, scale), stream) && ok;
        };
        std::array<float, 512> left {}, right {};
        const auto run = [&] (int blocks)
        {
            for (int i = 0; i < blocks; ++i)
                studio.engine.process (left.data(), right.data(), 512);
        };

        draw ("start");
        studio.newProject (0);
        studio.setPlaysTrack (true);
        studio.engine.seek (52);
        window.openMachine ({});
        studio.togglePlay();
        run (500);
        draw ("mixer");
        studio.setPlaysTrack (false);
        for (const auto part : { house::leadPart, house::samplerPart })
            studio.pressPad (part, 1);
        run (400);
        for (int p = 0; p < house::numParts; ++p)
        {
            window.openMachine (static_cast<house::Part> (p));
            draw (juce::String ("machine-") + parts::all[static_cast<std::size_t> (p)].name);
            if (window.machine->panel != nullptr)
            {
                window.machine->showPanel (true);
                draw (juce::String ("sound-") + parts::all[static_cast<std::size_t> (p)].name);
            }
        }
        // A loop is cut out of one of the sample projects
        auto other = house::makeTemplate (4);
        other.settings.bpm = 127.0f;
        const auto song = work.getChildFile ("Disco record.wav");
        ok = exporting::toWav (other, exporting::wholeTrack, song).wasOk() && ok;
        window.loadSample ({}, song);
        draw ("cutter-loading");
        for (int i = 0; i < 6000 && ! window.cutter->isReady(); ++i)
        {
            juce::Thread::sleep (10);
            window.refresh();
        }
        window.cutter->jumpTo (90.0 * 44100.0);
        window.cutter->listen (true);
        run (100);
        draw ("cutter");
        window.cutter->setLoops (false);
        draw ("cutter-one-sound");
        window.cutter->setLoops (true);
        studio.newProject();
        window.cutter->use();
        window.closeCutter();
        draw ("machine-sampler-loop");

        window.openMachine (house::drumPart);
        for (const auto kit : { house::kit707, house::kit808 })
        {
            studio.change ([kit] (house::Settings& s) { s.kit = kit; });
            draw (kit == house::kit707 ? "drums-707" : "drums-808");
        }
    }
    work.deleteRecursively();
    std::cout << (ok ? "drew them to " : "couldn't draw to ") << folder.getFullPathName() << std::endl;
    return ok ? 0 : 1;
}
