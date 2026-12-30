#include "AudioOutput.h"
#include "MainComponent.h"

#include <juce_audio_utils/juce_audio_utils.h>

class JaquitasApplication final : public juce::JUCEApplication
{
public:
    JaquitasApplication() { Updater::waitForPreviousVersion (getCommandLineParameterArray()); }

    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String&) override
    {
        juce::PropertiesFile::Options options;
        options.applicationName = getApplicationName();
        options.filenameSuffix = ".settings";
        options.folderName = getApplicationName();
        options.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (options);
        const auto folders = Studio::Folders::usual();
        const auto isFirstTime = ! folders.lastSession.existsAsFile();
        studio = std::make_unique<Studio> (folders);
        window = std::make_unique<Window> (*this);
        if (isFirstTime)
            window->main->openPath();

        const auto saved = settings->getXmlValue ("soundcard");
        const auto error = devices.initialise (0, 2, saved.get(), true);
        devices.addAudioCallback (&output());
        if (error.isNotEmpty() || devices.getCurrentAudioDevice() == nullptr)
            window->main->say ("There's no sound yet. Press Sound to choose your speakers", true);
        window->main->updater.removePreviousVersion(); // this one works
        window->main->updater.check();
    }

    void shutdown() override
    {
        dialog.deleteAndZero();
        if (audio != nullptr)
            devices.removeAudioCallback (audio.get());
        if (const auto state = devices.createStateXml())
            settings->setValue ("soundcard", state.get());
        devices.closeAudioDevice();
        if (window != nullptr)
            settings->setValue ("window", window->getWindowStateAsString());
        window.reset();
        audio.reset();
        studio.reset(); // remembers the session
        settings.reset();
        if (newVersion != juce::File())
            Updater::startNewVersion (newVersion);
    }

    void systemRequestedQuit() override { quit(); }

private:
    AudioOutput& output()
    {
        if (audio == nullptr)
            audio = std::make_unique<AudioOutput> (studio->engine);
        return *audio;
    }

    void showSoundSettings()
    {
        if (dialog != nullptr)
            return dialog->toFront (true);
        auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (devices, 0, 0, 2, 2, false, false, true, false);
        selector->setSize (520, 360);
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (selector.release());
        options.dialogTitle = "Sound";
        options.dialogBackgroundColour = juce::Colour (0xff2a2d2f);
        options.useNativeTitleBar = true;
        options.resizable = false;
        dialog = options.launchAsync();
    }

    class Window final : public juce::DocumentWindow
    {
    public:
        explicit Window (JaquitasApplication& app) : DocumentWindow (JUCE_APPLICATION_NAME_STRING, look::table, allButtons)
        {
            auto content = std::make_unique<MainComponent> (*app.studio);
            main = content.get();
            main->onSoundSettings = [&app] { app.showSoundSettings(); };
            main->onRestart = [&app] (const juce::File& updated)
            {
                app.newVersion = updated;
                app.quit();
            };
            setUsingNativeTitleBar (true);
            setContentOwned (new ScaledView (std::move (content)), true);
            setResizable (true, false);
            setResizeLimits (800, 450, 16384, 16384);
            if (! restoreWindowStateFromString (app.settings->getValue ("window")))
            {
                centreWithSize (getWidth(), getHeight());
                setFullScreen (true); // maximised, since a laptop has no space to spare
            }
            setVisible (true);
            main->grabKeyboardFocus();
        }

        void closeButtonPressed() override { getInstance()->systemRequestedQuit(); }
        void activeWindowStatusChanged() override
        {
            DocumentWindow::activeWindowStatusChanged();
            if (isActiveWindow() && main != nullptr)
                main->grabKeyboardFocus();
        }

        MainComponent* main = nullptr;
    };

    std::unique_ptr<juce::PropertiesFile> settings;
    std::unique_ptr<Studio> studio;
    juce::AudioDeviceManager devices;
    std::unique_ptr<AudioOutput> audio;
    std::unique_ptr<Window> window;
    juce::Component::SafePointer<juce::DialogWindow> dialog;
    juce::File newVersion; // to start once this one has closed
};

START_JUCE_APPLICATION (JaquitasApplication)
