#include <melatonin_inspector/melatonin_inspector.h>

//==============================================================================
class DummyApp : public juce::JUCEApplication
{
public:
    void initialise (const juce::String&) override
    {
        mainWindow.reset (new MainWindow (getApplicationName()));
        inspector = std::make_unique<melatonin::Inspector> (*mainWindow, false);
        inspector->setVisible (true);

        // on CI, we start this as a background process
        juce::Process::makeForegroundProcess();
        mainWindow->toFront(true);
    }

    void shutdown() override
    {
        mainWindow = nullptr;
    }

    const juce::String getApplicationName() override { return "dummy"; }
    const juce::String getApplicationVersion() override { return "v1"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void systemRequestedQuit() override { quit(); }

    void anotherInstanceStarted (const juce::String&) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        MainWindow (juce::String name) : DocumentWindow (name,
            juce::Colours::lightgrey,
            DocumentWindow::allButtons)
        {
            testButton.setComponentID ("test_button");
            testButton.setButtonText ("Click Me!");
            addAndMakeVisible (testButton);

            testSlider.setComponentID ("test_slider");
            testSlider.setRange (0.0, 100.0);
            addAndMakeVisible (testSlider);

            testLabel.setComponentID ("test_label");
            testLabel.setText ("Initial Text", juce::dontSendNotification);
            addAndMakeVisible (testLabel);

            centreWithSize (300, 200);
            setVisible (true);
        }

        void resized() override
        {
            DocumentWindow::resized();
            auto area = getLocalBounds().reduced(10);
            testButton.setBounds (area.removeFromTop (30));
            area.removeFromTop (10);
            testSlider.setBounds (area.removeFromTop (40));
            area.removeFromTop (10);
            testLabel.setBounds (area.removeFromTop (30));
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

    private:
        juce::TextButton testButton;
        juce::Slider testSlider;
        juce::Label testLabel;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<melatonin::Inspector> inspector;
};

START_JUCE_APPLICATION (DummyApp)
