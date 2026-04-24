#include <melatonin_inspector/melatonin_inspector.h>

//==============================================================================
class ComponentWithCustomProperties : public juce::Component
{
public:
    ComponentWithCustomProperties()
    {
        // Add various types of custom properties
        getProperties().set ("customString", "Hello Custom Properties!");
        getProperties().set ("customInt", 42);
        getProperties().set ("customBool", true);
        getProperties().set ("customDouble", 3.14159);
        getProperties().set ("userID", 12345);
        getProperties().set ("isActive", false);
        getProperties().set ("createdAt", juce::Time::currentTimeMillis());
        
        setSize (200, 100);
    }
    
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::lightblue);
        g.setColour (juce::Colours::darkblue);
        g.drawText ("Component with Custom Properties", getLocalBounds(), juce::Justification::centred);
    }
};

class ComponentWithoutCustomProperties : public juce::Component
{
public:
    ComponentWithoutCustomProperties()
    {
        setSize (200, 100);
    }
    
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::lightgreen);
        g.setColour (juce::Colours::darkgreen);
        g.drawText ("Component WITHOUT Custom Properties", getLocalBounds(), juce::Justification::centred);
    }
};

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

    const juce::String getApplicationName() override { return "Custom Properties Test"; }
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
            setContentOwned (new ContentComponent(), true);
            centreWithSize (600, 400);
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
        
        class ContentComponent : public juce::Component
        {
        public:
            ContentComponent()
            {
                addAndMakeVisible (withProps);
                addAndMakeVisible (withoutProps);
            }
            
            void resized() override
            {
                auto area = getLocalBounds().reduced (20);
                withProps.setBounds (area.removeFromTop (120));
                area.removeFromTop (20);
                withoutProps.setBounds (area.removeFromTop (120));
            }
            
        private:
            ComponentWithCustomProperties withProps;
            ComponentWithoutCustomProperties withoutProps;
        };

    private:
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

private:
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<melatonin::Inspector> inspector;
};

START_JUCE_APPLICATION (DummyApp)
