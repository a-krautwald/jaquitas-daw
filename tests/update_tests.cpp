#include "app/Updater.h"

#include <iostream>

/** Usage: update_tests <Jaquitas.exe> <package.zip>. Runs a copy of the app, has it replaced by the package while it's
    running, and starts it again.
    From Guitar Rack (github.com/a-krautwald/guitar-rack). */
namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
    failures += ok ? 0 : 1;
}

void testReplacingTheRunningApp (const juce::File& built, const juce::File& package)
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("jaquitas update test", "");
    const auto app = folder.getChildFile ("Jaquitas.exe"), previous = Updater::previousVersionOf (app);
    folder.createDirectory();
    check (built.copyFileTo (app), "a copy of the app");

    juce::MemoryBlock zip;
    package.loadFileAsData (zip);
    {
        juce::ChildProcess running;
        check (running.start (juce::StringArray { app.getFullPathName() }, 0), "is started");
        juce::Thread::sleep (6000);
        check (running.isRunning(), "and stays open");

        const auto replaced = Updater::replace (app, zip);
        check (replaced.wasOk(), "it can be replaced while it's running " + replaced.getErrorMessage());
        check (running.isRunning() && previous.existsAsFile() && app.existsAsFile(), "and goes on running");
        check (! previous.deleteFile(), "as the previous version, which Windows holds on to");
        running.kill();
        running.waitForProcessToFinish (10000);
    }

    juce::ChildProcess updated;
    check (updated.start (juce::StringArray { app.getFullPathName(), "--after-update", "1" }, 0), "the new version starts");
    juce::Thread::sleep (6000);
    check (updated.isRunning(), "and stays open");
    check (! previous.exists(), "and clears away the previous one");
    updated.kill();
    updated.waitForProcessToFinish (10000);
    juce::Thread::sleep (500);
    folder.deleteRecursively();
}

void testWaitingForThePreviousVersion()
{
   #if JUCE_WINDOWS
    // Something that closes by itself after about three seconds
    juce::ChildProcess other;
    check (other.start (juce::StringArray { "powershell", "-NoProfile", "-Command", "$PID; Start-Sleep 3" }), "another program is running");
    char line[16] {};
    for (int i = 0; i < 15 && other.readProcessOutput (line + i, 1) == 1 && line[i] != '\n'; ++i) {}
    const auto before = juce::Time::getMillisecondCounter();
    Updater::waitForPreviousVersion ({ "--after-update", juce::String (line).trim() });
    const auto waited = juce::Time::getMillisecondCounter() - before;
    check (waited > 1500 && waited < 14000 && ! other.isRunning(), "a new version waits until it has closed: " + juce::String (waited) + " ms");
   #endif
}

void testAddresses()
{
    Updater updater;
    juce::MemoryBlock result;
    for (const auto* url : { "http://github.com/a-krautwald/jaquitas-daw", "https://example.com/", "https://github.com.example.com/", "https://github.com@example.com/", "https://evilgithubusercontent.com/" })
        check (updater.fetch (url, result, 1000000, [] (juce::int64) { return true; }).failed(), juce::String ("nothing is fetched from ") + url);
}
} // namespace

int main (int argc, char* argv[])
{
    if (argc < 3)
        return 1;
    const auto file = [] (const char* path) { return juce::File::getCurrentWorkingDirectory().getChildFile (path); };
    testReplacingTheRunningApp (file (argv[1]), file (argv[2]));
    testWaitingForThePreviousVersion();
    testAddresses();
    std::cout << (failures == 0 ? "all passed" : juce::String (failures) + " failed") << std::endl;
    return failures == 0 ? 0 : 1;
}
