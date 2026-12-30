#pragma once

#include <juce_core/juce_core.h>

#include <optional>

/** Finds out whether there's a newer version on GitHub, and puts it in place of this one.

    What makes an update genuine: the address is fixed to this app's own repository, both the answer and the download
    come over HTTPS, and the download has to match the SHA-256 fingerprint that GitHub gives for it. It's as safe as the
    repository itself. verify() is the one place where a download is accepted, so a signature would be checked there. */
class Updater final : private juce::Thread
{
public:
    struct Release
    {
        juce::String version, sha256;
        juce::int64 size = 0;

        juce::String zipName() const { return "Jaquitas-" + version + "-windows-x64.zip"; }
        juce::String zipUrl() const;
        juce::String page() const;
    };

    enum class State
    {
        idle,
        checking,
        upToDate,
        available,
        downloading,
        installed, // starting the app again opens the new version
        failed
    };

    struct Status
    {
        State state = State::idle;
        Release release;     // when there's a newer one
        float progress = 0;  // of the download, from 0 to 1
        juce::String error;
    };

    Updater();
    ~Updater() override;

    /** These two return at once, and the status tells how it goes. They do nothing while either is still busy, or once an update is in place. */
    void check();
    void install();
    Status status() const;

    /** Gets what's at an address, up to a limit. Tells how much it has so far, and stops when that returns false. */
    using Progress = std::function<bool (juce::int64 bytes)>;
    using Fetch = std::function<juce::Result (const juce::String& url, juce::MemoryBlock& result, juce::int64 limit, const Progress&)>;
    /** Replace these to try it without the internet or on another file. */
    Fetch fetch;
    juce::File app = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    juce::String currentVersion { JUCE_APPLICATION_VERSION_STRING };

    //==============================================================================
    static juce::String latestUrl();
    static juce::String downloadPage();

    /** Understands GitHub's answer. Nothing if it isn't a release with a download that this app could check. */
    static std::optional<Release> read (const juce::String& json);
    static bool isNewer (const juce::String& version, const juce::String& than);

    /** Whether the download is what GitHub says it published. */
    static juce::Result verify (const Release&, const juce::MemoryBlock& zip);

    /** Replaces the app, which may be running, with the one in the zip. If it fails the old one is still there. */
    static juce::Result replace (const juce::File& app, const juce::MemoryBlock& zip);

    /** The version before stays next to the new one until that has started. */
    static juce::File previousVersionOf (const juce::File& app);
    void removePreviousVersion() const { previousVersionOf (app).deleteFile(); }

    /** Starts the new version, which first waits for this one to close. */
    static bool startNewVersion (const juce::File& app);
    static void waitForPreviousVersion (const juce::StringArray& commandLine);

private:
    void run() override;
    bool isBusyOrDone() const;
    void runCheck();
    void runInstall();
    void set (const Status&);
    void fail (const juce::String& error);
    juce::Result fetchFromWeb (const juce::String& url, juce::MemoryBlock&, juce::int64 limit, const Progress&);

    juce::CriticalSection lock;
    Status current;
    bool installing = false; // what the thread is for
    std::unique_ptr<juce::WebInputStream> connection; // so that closing the app doesn't have to wait for it

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Updater)
};
