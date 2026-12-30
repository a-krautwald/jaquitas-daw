#include "Updater.h"

// From Guitar Rack (github.com/a-krautwald/guitar-rack).

#include <juce_cryptography/juce_cryptography.h>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#endif

namespace
{
const juce::String repository { "a-krautwald/jaquitas-daw" };
const juce::String executableInZip { "Jaquitas.exe" };
const juce::String afterUpdate { "--after-update" };
constexpr juce::int64 largestAnswer = 1 << 20, largestDownload = 200 << 20;

/** Three numbers, such as 0.15.0. Nothing for anything else. */
std::optional<std::array<int, 3>> numbersIn (const juce::String& version)
{
    const auto parts = juce::StringArray::fromTokens (version, ".", {});
    if (parts.size() != 3)
        return {};
    std::array<int, 3> numbers {};
    for (int i = 0; i < 3; ++i)
    {
        if (parts[i].isEmpty() || parts[i].length() > 6 || ! parts[i].containsOnly ("0123456789"))
            return {};
        numbers[static_cast<size_t> (i)] = parts[i].getIntValue();
    }
    return numbers;
}

/** GitHub hands downloads over to its own file servers, and nobody else gets to send one. */
bool isGitHub (const juce::String& url)
{
    if (! url.startsWithIgnoreCase ("https://"))
        return false;
    const auto host = url.substring (8).initialSectionNotContaining ("/?#").toLowerCase();
    return host == "github.com" || host == "api.github.com"
           || (host.endsWith (".githubusercontent.com") && host.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-."));
}

/** Virus scanners like to hold on to a new program for a moment. */
bool rename (const juce::File& from, const juce::File& to)
{
    for (int attempt = 0; attempt < 15; ++attempt)
    {
        if (attempt > 0)
            juce::Thread::sleep (200);
        if (! to.exists() && from.moveFileTo (to))
            return true;
    }
    return false;
}

/** All of one file in the zip, or nothing. */
juce::MemoryBlock contentsOf (juce::ZipFile& zip, int index)
{
    juce::MemoryBlock contents;
    const auto expected = zip.getEntry (index)->uncompressedSize;
    if (const std::unique_ptr<juce::InputStream> in { zip.createStreamForEntry (index) }; in != nullptr && expected > 0 && expected <= largestDownload)
        in->readIntoMemoryBlock (contents, expected);
    if (static_cast<juce::int64> (contents.getSize()) != expected)
        contents.reset();
    return contents;
}

bool write (const juce::File& file, const juce::MemoryBlock& contents)
{
    {
        juce::FileOutputStream out (file);
        if (! out.openedOk() || ! out.setPosition (0) || out.truncate().failed() || ! out.write (contents.getData(), contents.getSize()))
            return false;
        out.flush();
        if (out.getStatus().failed())
            return false;
    }
    return file.getSize() == static_cast<juce::int64> (contents.getSize());
}
} // namespace

//==============================================================================
juce::String Updater::latestUrl()    { return "https://api.github.com/repos/" + repository + "/releases/latest"; }
juce::String Updater::downloadPage() { return "https://github.com/" + repository + "/releases/latest"; }

juce::String Updater::Release::zipUrl() const { return "https://github.com/" + repository + "/releases/download/v" + version + "/" + zipName(); }
juce::String Updater::Release::page() const   { return "https://github.com/" + repository + "/releases/tag/v" + version; }

std::optional<Updater::Release> Updater::read (const juce::String& json)
{
    const auto answer = juce::JSON::parse (json);
    const auto tag = answer["tag_name"].toString();
    Release release;
    release.version = tag.substring (1);
    if (! tag.startsWithChar ('v') || ! numbersIn (release.version))
        return {};

    if (const auto* assets = answer["assets"].getArray())
        for (const auto& asset : *assets)
        {
            if (asset["name"].toString() != release.zipName())
                continue;
            const auto digest = asset["digest"].toString();
            release.sha256 = digest.fromFirstOccurrenceOf ("sha256:", false, false).toLowerCase();
            release.size = static_cast<juce::int64> (asset["size"]);
            if (digest.startsWith ("sha256:") && release.sha256.length() == 64 && release.sha256.containsOnly ("0123456789abcdef")
                && release.size > 0 && release.size <= largestDownload)
                return release;
        }
    return {};
}

bool Updater::isNewer (const juce::String& version, const juce::String& than)
{
    const auto a = numbersIn (version), b = numbersIn (than);
    return a && b && *a > *b;
}

juce::Result Updater::verify (const Release& release, const juce::MemoryBlock& zip)
{
    if (static_cast<juce::int64> (zip.getSize()) != release.size || juce::SHA256 (zip).toHexString() != release.sha256)
        return juce::Result::fail ("The download isn't the file that was published, so it wasn't used.");
    return juce::Result::ok();
}

//==============================================================================
juce::File Updater::previousVersionOf (const juce::File& app)
{
    return app.getSiblingFile (app.getFileNameWithoutExtension() + " (previous)" + app.getFileExtension());
}

juce::Result Updater::replace (const juce::File& app, const juce::MemoryBlock& data)
{
    juce::MemoryInputStream stream (data, false);
    juce::ZipFile zip (stream);
    const auto index = zip.getIndexOfFileName (executableInZip);
    const auto program = index >= 0 ? contentsOf (zip, index) : juce::MemoryBlock();
    if (program.getSize() < 2 || std::memcmp (program.getData(), "MZ", 2) != 0)
        return juce::Result::fail ("The download doesn't have the app in it.");

    const auto folder = app.getParentDirectory();
    const auto fresh = app.getSiblingFile (app.getFileNameWithoutExtension() + " (new)" + app.getFileExtension()), previous = previousVersionOf (app);
    if (! write (fresh, program))
    {
        fresh.deleteFile();
        return juce::Result::fail ("Couldn't write to " + folder.getFullPathName());
    }

    // Windows won't let a running program be overwritten or deleted, but it can be renamed.
    previous.deleteFile();
    if (! rename (app, previous))
    {
        fresh.deleteFile();
        return juce::Result::fail ("Couldn't replace the app in " + folder.getFullPathName());
    }
    if (! rename (fresh, app))
    {
        const auto isBack = rename (previous, app);
        fresh.deleteFile();
        return juce::Result::fail (isBack ? "Couldn't replace the app in " + folder.getFullPathName()
                                          : "The app is now called " + previous.getFileName() + ", because it couldn't be replaced.");
    }

    // The readme and the licences too, unless the app was moved away from them. It works without, so nothing here is worth failing for.
    if (folder.getChildFile ("third-party").isDirectory())
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto name = zip.getEntry (i)->filename;
            const auto file = folder.getChildFile (name);
            if (i == index || name.endsWithChar ('/') || ! file.isAChildOf (folder))
                continue;
            if (const auto contents = contentsOf (zip, i); contents.getSize() > 0 && file.getParentDirectory().createDirectory())
                write (file, contents);
        }
    return juce::Result::ok();
}

bool Updater::startNewVersion (const juce::File& app)
{
    juce::String arguments (afterUpdate);
   #if JUCE_WINDOWS
    arguments << " " << juce::String (static_cast<juce::int64> (GetCurrentProcessId()));
   #endif
    return app.startAsProcess (arguments);
}

void Updater::waitForPreviousVersion (const juce::StringArray& commandLine)
{
    const auto position = commandLine.indexOf (afterUpdate);
    if (position < 0)
        return;
   #if JUCE_WINDOWS
    // Only one can run at a time, and the soundcard has to be free. It may have closed already.
    if (auto* process = OpenProcess (SYNCHRONIZE, FALSE, static_cast<DWORD> (commandLine[position + 1].getLargeIntValue())))
    {
        WaitForSingleObject (process, 15000);
        CloseHandle (process);
    }
   #endif
}

//==============================================================================
Updater::Updater() : Thread ("Updater")
{
    fetch = [this] (const juce::String& url, juce::MemoryBlock& result, juce::int64 limit, const Progress& progress) { return fetchFromWeb (url, result, limit, progress); };
}

Updater::~Updater()
{
    signalThreadShouldExit();
    {
        const juce::ScopedLock sl (lock);
        if (connection != nullptr)
            connection->cancel();
    }
    stopThread (-1); // never by force, which could leave the app half replaced
}

Updater::Status Updater::status() const
{
    const juce::ScopedLock sl (lock);
    return current;
}

void Updater::set (const Status& s)
{
    const juce::ScopedLock sl (lock);
    current = s;
}

void Updater::fail (const juce::String& error)
{
    auto s = status();
    s.state = State::failed;
    s.error = error;
    set (s);
}

bool Updater::isBusyOrDone() const
{
    const auto state = status().state;
    return state == State::checking || state == State::downloading || state == State::installed;
}

void Updater::check()
{
    if (isBusyOrDone())
        return;
    stopThread (-1); // it has finished, but may not quite have ended
    installing = false;
    set ({ State::checking, {}, 0.0f, {} });
    startThread (Priority::low);
}

void Updater::install()
{
    const auto s = status();
    if (isBusyOrDone() || s.release.version.isEmpty())
        return;
    stopThread (-1);
    installing = true;
    set ({ State::downloading, s.release, 0.0f, {} });
    startThread (Priority::low);
}

void Updater::run()
{
    if (installing)
        runInstall();
    else
        runCheck();
}

void Updater::runCheck()
{
    juce::MemoryBlock answer;
    if (const auto fetched = fetch (latestUrl(), answer, largestAnswer, [this] (juce::int64) { return ! threadShouldExit(); }); fetched.failed())
        return fail (fetched.getErrorMessage());

    const auto release = read (answer.toString());
    if (! release)
        return fail ("GitHub's answer wasn't understood.");
    if (isNewer (release->version, currentVersion))
        set ({ State::available, *release, 0.0f, {} });
    else
        set ({ State::upToDate, {}, 0.0f, {} });
}

void Updater::runInstall()
{
    const auto release = status().release;
    juce::MemoryBlock zip;
    const auto fetched = fetch (release.zipUrl(), zip, release.size, [this, &release] (juce::int64 bytes)
    {
        set ({ State::downloading, release, static_cast<float> (bytes) / static_cast<float> (release.size), {} });
        return ! threadShouldExit();
    });
    if (fetched.failed())
        return fail (fetched.getErrorMessage());
    if (const auto genuine = verify (release, zip); genuine.failed())
        return fail (genuine.getErrorMessage());
    if (threadShouldExit())
        return;
    if (const auto replaced = replace (app, zip); replaced.failed())
        return fail (replaced.getErrorMessage());
    set ({ State::installed, release, 1.0f, {} });
}

//==============================================================================
juce::Result Updater::fetchFromWeb (const juce::String& address, juce::MemoryBlock& result, juce::int64 limit, const Progress& progress)
{
    const juce::ScopeGuard close { [this]
    {
        const juce::ScopedLock sl (lock);
        connection.reset();
    } };
    const auto noConnection = juce::Result::fail ("Couldn't reach GitHub. Check your internet connection.");

    auto url = address;
    for (int redirects = 0; redirects < 5; ++redirects)
    {
        if (! isGitHub (url))
            return juce::Result::fail ("The download was sent somewhere other than GitHub, so it was stopped.");

        auto next = std::make_unique<juce::WebInputStream> (juce::URL::createWithoutParsing (url), false);
        next->withConnectionTimeout (15000).withNumRedirectsToFollow (0); // each one is looked at here first
        if (url.startsWith ("https://api."))
            next->withExtraHeaders ("Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28");
        auto& stream = *next;
        {
            const juce::ScopedLock sl (lock);
            connection = std::move (next);
        }
        if (threadShouldExit() || ! stream.connect (nullptr))
            return noConnection;

        const auto code = stream.getStatusCode();
        if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308)
        {
            url = stream.getResponseHeaders()["Location"];
            continue;
        }
        if (code == 403 || code == 429)
            return juce::Result::fail ("GitHub is busy. Try again in an hour.");
        if (code == 404)
            return juce::Result::fail ("There's no published version yet.");
        if (code != 200)
            return code == 0 ? noConnection : juce::Result::fail ("GitHub answered with error " + juce::String (code) + ".");

        const auto length = stream.getTotalLength();
        std::array<char, 32768> buffer;
        for (;;)
        {
            const auto count = stream.read (buffer.data(), static_cast<int> (buffer.size()));
            if (count <= 0)
                break;
            result.append (buffer.data(), static_cast<size_t> (count));
            const auto total = static_cast<juce::int64> (result.getSize());
            if (total > limit)
                return juce::Result::fail ("The download is larger than it should be, so it was stopped.");
            if (! progress (total))
                return juce::Result::fail ("The download was stopped.");
        }
        if (length >= 0 && static_cast<juce::int64> (result.getSize()) != length)
            return juce::Result::fail ("The connection was lost before the download was finished.");
        return juce::Result::ok();
    }
    return juce::Result::fail ("The download kept being sent elsewhere, so it was stopped.");
}
