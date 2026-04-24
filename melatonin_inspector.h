/*
BEGIN_JUCE_MODULE_DECLARATION

ID:                 melatonin_inspector
vendor:             Sudara
version:            1.4.0
name:               Melatonin Inspector
description:        A component inspector for JUCE, inspired by Figma, web inspector and Jim Credland's Component Debugger
license:            MIT
dependencies:       juce_gui_basics, juce_gui_extra
minimumCppStandard: 17

END_JUCE_MODULE_DECLARATION
*/
#pragma once

#ifndef PERFETTO
    #define TRACE_COMPONENT(...)
    #define TRACE_EVENT(category, ...)
    #define TRACE_EVENT_BEGIN(category, ...)
    #define TRACE_EVENT_END(category)
#endif

#include "melatonin/lookandfeel.h"
#include "melatonin_inspector/melatonin/components/overlay.h"
#include "melatonin_inspector/melatonin/helpers/inspector_settings.h"
#include "melatonin_inspector/melatonin/helpers/overlay_mouse_listener.h"
#include "melatonin_inspector/melatonin/inspector_component.h"
#include "melatonin_inspector/melatonin/mcp_http_server.h"
#include <melatonin_inspector/melatonin/components/fps_meter.h>
#include <melatonin_inspector/melatonin/components/undo_manager_inspector.h>

namespace melatonin
{
    class Inspector : public juce::ComponentListener, public juce::DocumentWindow, private juce::Timer, public juce::FocusChangeListener
    {
    public:
        class InspectorKeyCommands : public juce::KeyListener
        {
        public:
            explicit InspectorKeyCommands (Inspector& i) : inspector (i) {}
            Inspector& inspector;

            bool keyPressed (const juce::KeyPress& keyPress, Component* /*originatingComponent*/) override
            {
#if JUCE_WINDOWS
                bool modifierPresent = juce::ModifierKeys::getCurrentModifiers().isCtrlDown();
#else
                bool modifierPresent = juce::ModifierKeys::getCurrentModifiers().isCommandDown();
#endif
                if (keyPress.isKeyCurrentlyDown ('I') && modifierPresent)
                {
                    inspector.toggle();
                    return true;
                }

                if (keyPress.isKeyCode (juce::KeyPress::escapeKey))
                {
                    if (inspector.inspectorEnabled)
                    {
                        inspector.clearSelections();
                    }
                    return true;
                }

                // let the keypress propagate
                return false;
            }
        };

        explicit Inspector (juce::Component& rootComponent, bool inspectorEnabledAtStart = true)
            : juce::DocumentWindow ("Melatonin Inspector", colors::background, 7, true)
        {
            TRACE_COMPONENT();
            this->addKeyListener (&keyListener);

            setRoot (rootComponent);

            // needs to come before the LNF
            restoreBoundsIfNeeded();

            restoreStateFromProps();

            // use our own lnf for both overlay and inspector
            setLookAndFeel (&inspectorLookAndFeel);
            overlay.setLookAndFeel (&inspectorLookAndFeel);
            inspectorComponent.setLookAndFeel (&inspectorLookAndFeel);

            setUsingNativeTitleBar (true);
            setContentNonOwned (&inspectorComponent, true);
            setupCallbacks();
            setupMcpServer();

            setResizable (true, false); // calls resized

            toggle (inspectorEnabledAtStart);
        }

        ~Inspector() override
        {
            clearRoot();

            this->removeKeyListener (&keyListener);

            // the mouse listener is owned and removes itself on destruction
            if (selectionMode == FOLLOWS_FOCUS)
                juce::Desktop::getInstance().removeFocusChangeListener (this);

            // needed, otherwise removing look and feel will save bounds
            settings->props.reset();
            setLookAndFeel (nullptr);
        }

        void setUndoManager (juce::UndoManager* newUndoManager)
        {
            undoManager = newUndoManager;
        }

        void setRoot (juce::Component& rootComponent)
        {
            clearRoot();

            root = &rootComponent;

            root->addChildComponent (overlay);
            overlay.setBounds (root->getLocalBounds());
            root->addComponentListener (this);

            // allow us to open/close the inspector by key command
            // bit sketchy because we're modifying the source app to accept key focus
            root->addKeyListener (&keyListener);
            root->setWantsKeyboardFocus (true);

            fpsMeter.setRoot (*root);
            overlayMouseListener.setRoot (*root);
            inspectorComponent.setRoot (*root);
        }

        void clearRoot()
        {
            if (root == nullptr)
                return;

            root->removeKeyListener (&keyListener);
            root->removeComponentListener (this);

            fpsMeter.clearRoot();
            overlayMouseListener.clearRoot();
            inspectorComponent.clearRoot();
        }

        void moved() override
        {
            TRACE_COMPONENT();
            DocumentWindow::resized();
            saveBounds();
        }

        void resized() override
        {
            TRACE_COMPONENT();
            DocumentWindow::resized();
            saveBounds();
        }

        // this is a bit brittle and called a bit too frequently
        // for example 4-5 times on construction
        void saveBounds()
        {
            TRACE_COMPONENT();
            if (settings->props == nullptr)
                return;

            settings->props->setValue ("x", getX());
            settings->props->setValue ("y", getY());

            // only overwrite width/height when inspectorEnabled.
            // the disabled dimensions are fixed,
            // so this lets us "open back up" when re-enabling
            if (inspectorEnabled)
            {
                settings->props->setValue ("inspectorEnabledWidth", getWidth());
                settings->props->setValue ("inspectorEnabledHeight", getHeight());
            }

            settings->saveIfNeeded();
        }

        void restoreBoundsIfNeeded()
        {
            TRACE_COMPONENT();
            // disabled is a fixed 380x400
            // inspectorEnabled must be at least 700x800
            auto minWidth = inspectorEnabled ? 700 : 380;
            auto minHeight = inspectorEnabled ? 800 : 400;

            auto x = settings->props->getIntValue ("x", 50);
            auto y = settings->props->getIntValue ("y", 50);

            if (inspectorEnabled)
            {
                auto width = settings->props->getIntValue ("inspectorEnabledWidth", minWidth);
                auto height = settings->props->getIntValue ("inspectorEnabledHeight", minHeight);

                // Note: Ideally we'd call setResizable but it recreates the desktop window
                // which adds >30ms in Debug with little change of behavior
                // setResizable (true, false);

                setResizeLimits (minWidth, minHeight, 1200, 1200);
                setBounds (x, y, width, height);
            }
            else
            {
                // decrease the resize limits first for the setSize call to work!
                // the order of these calls matters a lot
                setResizeLimits (minWidth, minHeight, minWidth, minHeight);
                setBounds (x, y, minWidth, minHeight);

                // Keep this commented out, as it will recreate the desktop window
                // setResizable (false, false);
            }

            inspectorComponent.setBounds (getLocalBounds());
        }

        void outlineComponent (Component* c)
        {
            TRACE_COMPONENT();

            // don't dogfood the overlay
            if (!inspectorEnabled || overlay.isParentOf (c) || selectionLock)
                return;

            overlay.outlineComponent (c);
            inspectorComponent.displayComponentInfo (c, true);
        }

        void outlineDistanceCallback (Component* c)
        {
            TRACE_COMPONENT();

            if (!inspectorEnabled || overlay.isParentOf (c))
                return;

            overlay.outlineDistanceCallback (c);
        }

        void selectComponent (Component* c, bool shouldCollapseTree = false)
        {
            TRACE_COMPONENT();

            if (!inspectorEnabled || overlay.isParentOf (c) || selectionLock)
                return;

            overlay.selectComponent (c);
            inspectorComponent.selectComponent (c, shouldCollapseTree);
        }

        void dragComponent (Component* c, const juce::MouseEvent& e)
        {
            TRACE_COMPONENT();

            if (!inspectorEnabled || overlay.isParentOf (c))
                return;

            overlay.dragSelectedComponent (e);
            inspectorComponent.displayComponentInfo (c);
        }

        void startDragComponent (Component* c, const juce::MouseEvent& e)
        {
            TRACE_COMPONENT();

            if (!inspectorEnabled || overlay.isParentOf (c))
                return;

            overlay.startDraggingComponent (e);
        }

        void clearSelections()
        {
            TRACE_COMPONENT();

            inspectorComponent.deselectComponent();
            overlay.outlineComponent (nullptr);
            overlay.selectComponent (nullptr);
        }

        // closing the window means turning off the inspector
        void closeButtonPressed() override
        {
            if (onClose)
            {
                // you can provide a callback to destroy the inspector
                onClose();
            }
            else
            {
                // otherwise we'll just hide it
                toggle (false);
                setVisible (false);
            }
        }

        void toggle (bool newStatus)
        {
            TRACE_COMPONENT();

            // the DocumentWindow always stays open, even when disabled
            setVisible (true);

            inspectorEnabled = newStatus;
            inspectorComponent.toggle (newStatus);
            restoreBoundsIfNeeded();

            overlay.setVisible (newStatus);
            if (newStatus)
            {
                if (selectionMode == FOLLOWS_MOUSE)
                    // without this, target apps that have UI to open the inspector
                    // will select that piece of UI within the same click, see #70
                    callAfterDelay (500, [safeThis = juce::Component::SafePointer<Inspector> (this)] {
                        if (safeThis == nullptr)
                            return;

                        safeThis->overlayMouseListener.enable();
                    });
            }
            else
            {
                clearSelections();
                overlayMouseListener.disable();
            }
        }

        void toggle()
        {
            toggle (!inspectorEnabled);
        }

        void setRootFollowsComponentUnderMouse (bool follow)
        {
            rootFollowsComponentUnderMouse = follow;

            if (rootFollowsComponentUnderMouse)
                startTimerHz (25);
            else
                stopTimer();
        }

        std::function<void()> onClose;

    private:
        juce::SharedResourcePointer<InspectorSettings> settings;
        juce::UndoManager* undoManager = nullptr;
        InspectorLookAndFeel inspectorLookAndFeel;
        std::unique_ptr<UndoManagerInspector> undoManagerInspector;
        InspectorComponent inspectorComponent;
        juce::Component::SafePointer<juce::Component> root;
        bool inspectorEnabled = false;
        bool selectionLock = false;
        Overlay overlay;
        FPSMeter fpsMeter;
        OverlayMouseListener overlayMouseListener;
        InspectorKeyCommands keyListener { *this };
        McpHttpServer mcpHttpServer { 8080 };
        bool rootFollowsComponentUnderMouse = false;

        // Resize our overlay when the root component changes
        void componentMovedOrResized (Component& rootComponent, bool wasMoved, bool wasResized) override
        {
            if (wasResized || wasMoved)
            {
                overlay.setBounds (rootComponent.getLocalBounds());
            }
        }

        void componentBeingDeleted (juce::Component& component) override
        {
            if (&component == root)
            {
                clearRoot();

                juce::Timer::callAfterDelay (50, [this, safeThis = juce::Component::SafePointer<Inspector> (this)] {
                    if (safeThis == nullptr)
                        return;

                    auto& d = juce::Desktop::getInstance();
                    for (int i = 0; i < d.getNumComponents(); i++)
                    {
                        if (auto c = d.getComponent (i); c != nullptr && c != this)
                        {
                            setRoot (*c);
                            return;
                        }
                    }
                });
            }
        }

        void globalFocusChanged (Component* focusedComponent) override
        {
            // ignore nullptr focus events, they are frequent and cause glitchiness
            if (focusedComponent == nullptr)
                return;

            // This gets sent all components, even subcomponents of the inspector itself
            // (which is undesirable since we're not dogfoodiing).
            if (focusedComponent->getPeer() == root->getPeer())
                selectComponent (focusedComponent);
        }

        void timerCallback() override
        {
            for (auto& ms : juce::Desktop::getInstance().getMouseSources())
                if (auto c = ms.getComponentUnderMouse())
                    if (auto top = c->getTopLevelComponent(); top != nullptr && top != root && top != this)
                        setRoot (*top);
        }

        void setupCallbacks()
        {
            overlayMouseListener.outlineComponentCallback = [this] (Component* c) { this->outlineComponent (c); };
            overlayMouseListener.outlineDistanceCallback = [this] (Component* c) { this->outlineDistanceCallback (c); };
            overlayMouseListener.selectComponentCallback = [this] (Component* c) { this->selectComponent (c, true); };
            overlayMouseListener.componentStartDraggingCallback = [this] (Component* c, const juce::MouseEvent& e) { this->startDragComponent (c, e); };
            overlayMouseListener.componentDraggedCallback = [this] (Component* c, const juce::MouseEvent& e) { this->dragComponent (c, e); };
            overlayMouseListener.mouseExitCallback = [this] { if (this->inspectorEnabled) inspectorComponent.redisplaySelectedComponent(); };

            inspectorComponent.selectComponentCallback = [this] (Component* c) { this->selectComponent (c, false); };
            inspectorComponent.outlineComponentCallback = [this] (Component* c) { this->outlineComponent (c); };
            inspectorComponent.toggleCallback = [this] (const bool enable) { this->toggle (enable); };
            inspectorComponent.toggleOverlayCallback = [this] (const bool enable) {
                this->overlay.setVisible (enable);
                overlayMouseListener.enable();
            };
            inspectorComponent.toggleFPSCallback = [this] (const bool enable) {
                if (enable)
                    this->fpsMeter.setBounds (root->getLocalBounds().removeFromRight (60).removeFromTop (40));
                this->fpsMeter.setVisible (enable);
                settings->props->setValue ("fpsEnabled", enable);
            };

            inspectorComponent.toggleDragEnabledCallback = [this] (const bool enable) { this->setDraggingEnabled (enable); };
            inspectorComponent.toggleSelectionMode = [this] (const bool enable) { this->setSelectionMode (enable ? FOLLOWS_FOCUS : FOLLOWS_MOUSE); };
            inspectorComponent.toggleLockCallback = [this] (const bool enable) { this->setSelectionLock (enable); };
            inspectorComponent.toggleUndoManagerCallback = [this] (const bool enable) { this->toggleUndoManager (enable); };
        }

        void setupMcpServer()
        {
            mcpHttpServer.handleJsonRpcRequest = [this] (const juce::String& method, const juce::var& params) -> juce::String {
                juce::DynamicObject::Ptr responseObj = new juce::DynamicObject();
                responseObj->setProperty ("jsonrpc", "2.0");

                if (method == "initialize")
                {
                    juce::DynamicObject::Ptr result = new juce::DynamicObject();
                    juce::DynamicObject::Ptr serverInfo = new juce::DynamicObject();
                    serverInfo->setProperty ("name", "melatonin_inspector_mcp");
                    serverInfo->setProperty ("version", "1.0.0");
                    result->setProperty ("serverInfo", juce::var (serverInfo.get()));
                    result->setProperty ("protocolVersion", "2024-11-05");

                    juce::DynamicObject::Ptr capabilities = new juce::DynamicObject();
                    juce::DynamicObject::Ptr tools = new juce::DynamicObject();
                    capabilities->setProperty ("tools", juce::var (tools.get()));
                    result->setProperty ("capabilities", juce::var (capabilities.get()));

                    responseObj->setProperty ("result", juce::var (result.get()));
                }
                else if (method == "tools/list")
                {
                    juce::DynamicObject::Ptr result = new juce::DynamicObject();
                    juce::Array<juce::var> toolsArray;

                    { // Tool 1: get_component_tree
                        juce::DynamicObject::Ptr tool = new juce::DynamicObject();
                        tool->setProperty ("name", "get_component_tree");
                        tool->setProperty ("description", "Get the full JUCE component tree as JSON");
                        juce::DynamicObject::Ptr inputSchema = new juce::DynamicObject();
                        inputSchema->setProperty ("type", "object");
                        inputSchema->setProperty ("properties", juce::var (new juce::DynamicObject())); // no args required initially
                        tool->setProperty ("inputSchema", juce::var (inputSchema.get()));
                        toolsArray.add (juce::var (tool.get()));
                    }

                    { // Tool 2: click_component
                        juce::DynamicObject::Ptr tool = new juce::DynamicObject();
                        tool->setProperty ("name", "click_component");
                        tool->setProperty ("description", "Simulate a mouse click on a component by its component ID");
                        juce::DynamicObject::Ptr inputSchema = new juce::DynamicObject();
                        inputSchema->setProperty ("type", "object");
                        juce::DynamicObject::Ptr props = new juce::DynamicObject();
                        juce::DynamicObject::Ptr idProp = new juce::DynamicObject();
                        idProp->setProperty ("type", "string");
                        idProp->setProperty ("description", "The componentID of the target component");
                        props->setProperty ("targetId", juce::var (idProp.get()));
                        inputSchema->setProperty ("properties", juce::var (props.get()));
                        juce::Array<juce::var> required;
                        required.add ("targetId");
                        inputSchema->setProperty ("required", required);
                        tool->setProperty ("inputSchema", juce::var (inputSchema.get()));
                        toolsArray.add (juce::var (tool.get()));
                    }

                    { // Tool 3: set_slider_value
                        juce::DynamicObject::Ptr tool = new juce::DynamicObject();
                        tool->setProperty ("name", "set_slider_value");
                        tool->setProperty ("description", "Set the value of a juce::Slider component");
                        juce::DynamicObject::Ptr inputSchema = new juce::DynamicObject();
                        inputSchema->setProperty ("type", "object");
                        juce::DynamicObject::Ptr props = new juce::DynamicObject();
                        juce::DynamicObject::Ptr idProp = new juce::DynamicObject();
                        idProp->setProperty ("type", "string");
                        props->setProperty ("targetId", juce::var (idProp.get()));
                        juce::DynamicObject::Ptr valProp = new juce::DynamicObject();
                        valProp->setProperty ("type", "number");
                        props->setProperty ("value", juce::var (valProp.get()));
                        inputSchema->setProperty ("properties", juce::var (props.get()));
                        juce::Array<juce::var> required;
                        required.add ("targetId");
                        required.add ("value");
                        inputSchema->setProperty ("required", required);
                        tool->setProperty ("inputSchema", juce::var (inputSchema.get()));
                        toolsArray.add (juce::var (tool.get()));
                    }

                    { // Tool 4: set_text
                        juce::DynamicObject::Ptr tool = new juce::DynamicObject();
                        tool->setProperty ("name", "set_text");
                        tool->setProperty ("description", "Set the text of a juce::Label or juce::TextEditor component");
                        juce::DynamicObject::Ptr inputSchema = new juce::DynamicObject();
                        inputSchema->setProperty ("type", "object");
                        juce::DynamicObject::Ptr props = new juce::DynamicObject();
                        juce::DynamicObject::Ptr idProp = new juce::DynamicObject();
                        idProp->setProperty ("type", "string");
                        props->setProperty ("targetId", juce::var (idProp.get()));
                        juce::DynamicObject::Ptr textProp = new juce::DynamicObject();
                        textProp->setProperty ("type", "string");
                        props->setProperty ("text", juce::var (textProp.get()));
                        inputSchema->setProperty ("properties", juce::var (props.get()));
                        juce::Array<juce::var> required;
                        required.add ("targetId");
                        required.add ("text");
                        inputSchema->setProperty ("required", required);
                        tool->setProperty ("inputSchema", juce::var (inputSchema.get()));
                        toolsArray.add (juce::var (tool.get()));
                    }

                    result->setProperty ("tools", toolsArray);
                    responseObj->setProperty ("result", juce::var (result.get()));
                }
                else if (method == "tools/call")
                {
                    juce::String toolName = params.getProperty ("name", "").toString();

                    if (toolName == "get_component_tree")
                    {
                        auto result = new juce::DynamicObject();
                        juce::Array<juce::var> contentArray;

                        // Recursive lambda to serialize the component tree
                        std::function<juce::DynamicObject::Ptr (juce::Component*)> serializeComponent;
                        serializeComponent = [&] (juce::Component* comp) -> juce::DynamicObject::Ptr {
                            auto obj = new juce::DynamicObject();
                            obj->setProperty ("id", comp->getComponentID());
                            obj->setProperty ("name", comp->getName());

                            // Get class name (using melatonin helper if available, or just RTTI)
                            obj->setProperty ("className", juce::String (typeid (*comp).name()));

                            obj->setProperty ("visible", comp->isVisible());
                            if (auto* label = dynamic_cast<juce::Label*> (comp))
                                obj->setProperty ("text", label->getText());
                            else if (auto* textEditor = dynamic_cast<juce::TextEditor*> (comp))
                                obj->setProperty ("text", textEditor->getText());
                            else if (auto* button = dynamic_cast<juce::Button*> (comp))
                                obj->setProperty ("text", button->getButtonText());
                            else if (auto* slider = dynamic_cast<juce::Slider*> (comp))
                                obj->setProperty ("value", slider->getValue());

                            auto bounds = comp->getBounds();
                            auto boundsObj = new juce::DynamicObject();
                            boundsObj->setProperty ("x", bounds.getX());
                            boundsObj->setProperty ("y", bounds.getY());
                            boundsObj->setProperty ("w", bounds.getWidth());
                            boundsObj->setProperty ("h", bounds.getHeight());
                            obj->setProperty ("bounds", juce::var (boundsObj));

                            juce::Array<juce::var> children;
                            for (auto* child : comp->getChildren())
                            {
                                // Filter out our own inspector overlays
                                if (child != &overlay && child != &inspectorComponent && child != &fpsMeter)
                                {
                                    children.add (juce::var (serializeComponent (child).get()));
                                }
                            }

                            if (children.size() > 0)
                                obj->setProperty ("children", children);

                            return obj;
                        };

                        auto contentObj = new juce::DynamicObject();
                        contentObj->setProperty ("type", "text");

                        if (auto* safeRoot = root.getComponent())
                        {
                            auto treeObj = serializeComponent (safeRoot);
                            contentObj->setProperty ("text", juce::JSON::toString (juce::var (treeObj.get())));
                        }
                        else
                        {
                            contentObj->setProperty ("text", "Error: No root component available.");
                        }

                        contentArray.add (juce::var (contentObj));

                        result->setProperty ("content", contentArray);
                        result->setProperty ("isError", false);
                        responseObj->setProperty ("result", juce::var (result));
                    }
                    else if (toolName == "click_component" || toolName == "set_slider_value" || toolName == "set_text")
                    {
                        auto result = new juce::DynamicObject();
                        juce::Array<juce::var> contentArray;
                        auto contentObj = new juce::DynamicObject();
                        contentObj->setProperty ("type", "text");

                        juce::var toolArgsProp = params.getProperty ("arguments", juce::var());
                        if (auto* toolArgsObj = toolArgsProp.getDynamicObject())
                        {
                            juce::String targetId = toolArgsObj->getProperty ("targetId").toString();

                            // Simple tree search to find the component by ID
                            std::function<juce::Component*(juce::Component*, const juce::String&)> findComponentById;
                            findComponentById = [&] (juce::Component* comp, const juce::String& idToFind) -> juce::Component* {
                                if (comp->getComponentID() == idToFind || (comp->getComponentID().isEmpty() && comp->getName() == idToFind))
                                    return comp;
                                for (auto* child : comp->getChildren())
                                {
                                    if (auto* found = findComponentById (child, idToFind))
                                        return found;
                                }
                                return nullptr;
                            };

                            juce::Component* target = nullptr;
                            if (auto* safeRoot = root.getComponent())
                                target = findComponentById (safeRoot, targetId);

                            if (target != nullptr)
                            {
                                // We found the target. Execute the requested action, posting to message thread if we aren't on it
                                // Wait, we are probably in the McpHttpServer thread. We must use callAsync or MessageManager::callAsync.

                                if (toolName == "click_component")
                                {
                                    juce::MessageManager::callAsync ([safeTarget = juce::Component::SafePointer<juce::Component> (target)]() {
                                        if (auto* c = safeTarget.getComponent())
                                        {
                                            if (auto* btn = dynamic_cast<juce::Button*> (c))
                                            {
                                                btn->triggerClick();
                                            }
                                            else
                                            {
                                                // General mouse click synthesis if not a button
                                                juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(),
                                                    c->getLocalPoint (c, c->getLocalBounds().getCentre().toFloat()),
                                                    juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                                    1.0f,
                                                    0.0f,
                                                    0.0f,
                                                    0.0f,
                                                    0.0f,
                                                    c,
                                                    c,
                                                    juce::Time::getCurrentTime(),
                                                    c->getLocalPoint (c, c->getLocalBounds().getCentre().toFloat()),
                                                    juce::Time::getCurrentTime(),
                                                    1,
                                                    false);
                                                c->mouseDown (e);
                                                c->mouseUp (e);
                                            }
                                        }
                                    });
                                    contentObj->setProperty ("text", "Clicked " + targetId);
                                }
                                else if (toolName == "set_slider_value")
                                {
                                    double exactValue = (double) toolArgsObj->getProperty ("value");
                                    juce::MessageManager::callAsync ([safeTarget = juce::Component::SafePointer<juce::Component> (target), exactValue]() {
                                        if (auto* c = safeTarget.getComponent())
                                        {
                                            if (auto* slider = dynamic_cast<juce::Slider*> (c))
                                            {
                                                slider->setValue (exactValue, juce::sendNotificationSync);
                                            }
                                        }
                                    });
                                    contentObj->setProperty ("text", "Set slider " + targetId + " to " + juce::String (exactValue));
                                }
                                else if (toolName == "set_text")
                                {
                                    juce::String textToSet = toolArgsObj->getProperty ("text").toString();
                                    juce::MessageManager::callAsync ([safeTarget = juce::Component::SafePointer<juce::Component> (target), textToSet]() {
                                        if (auto* c = safeTarget.getComponent())
                                        {
                                            if (auto* label = dynamic_cast<juce::Label*> (c))
                                            {
                                                label->setText (textToSet, juce::sendNotificationSync);
                                            }
                                            else if (auto* editor = dynamic_cast<juce::TextEditor*> (c))
                                            {
                                                editor->setText (textToSet, true);
                                            }
                                        }
                                    });
                                    contentObj->setProperty ("text", "Set text on " + targetId + " to '" + textToSet + "'");
                                }

                                result->setProperty ("isError", false);
                            }
                            else
                            {
                                contentObj->setProperty ("text", "Component with ID '" + targetId + "' not found.");
                                result->setProperty ("isError", true);
                            }
                        }
                        else
                        {
                            contentObj->setProperty ("text", "No valid arguments object provided.");
                            result->setProperty ("isError", true);
                        }

                        contentArray.add (juce::var (contentObj));
                        result->setProperty ("content", contentArray);
                        responseObj->setProperty ("result", juce::var (result));
                    }
                    else
                    {
                        juce::DynamicObject::Ptr error = new juce::DynamicObject();
                        error->setProperty ("code", -32601);
                        error->setProperty ("message", "Tool not found");
                        responseObj->setProperty ("error", juce::var (error.get()));
                    }
                }
                else
                {
                    juce::DynamicObject::Ptr error = new juce::DynamicObject();
                    error->setProperty ("code", -32601);
                    error->setProperty ("message", "Method not found");
                    responseObj->setProperty ("error", juce::var (error.get()));
                }

                // If handling an external ID
                // responseObj->setProperty ("id", reqId);

                return juce::JSON::toString (juce::var (responseObj.get()));
            };
        }

        enum SelectionMode {
            FOLLOWS_MOUSE,
            FOLLOWS_FOCUS
        } selectionMode { FOLLOWS_MOUSE };

        void setSelectionMode (SelectionMode newMode)
        {
            if (newMode == selectionMode)
                return;

            // Out with the old
            switch (selectionMode)
            {
                case FOLLOWS_FOCUS:
                    selectComponent (nullptr);
                    juce::Desktop::getInstance().removeFocusChangeListener (this);
                    break;
                case FOLLOWS_MOUSE:
                    overlayMouseListener.disable();
                    break;
            }

            // And in with the new
            selectionMode = newMode;
            switch (selectionMode)
            {
                case FOLLOWS_FOCUS:
                    juce::Desktop::getInstance().addFocusChangeListener (this);
                    break;
                case FOLLOWS_MOUSE:
                    overlayMouseListener.enable();
                    break;
            }

            settings->props->setValue ("inspectorSelectionMode", selectionMode);
            settings->saveIfNeeded();
        }

        void setDraggingEnabled (const bool enable)
        {
            overlayMouseListener.enableDragging (enable);
            overlay.enableDragging (enable);
            settings->props->setValue ("enableDragging", enable);
        }

        void setSelectionLock (const bool enable)
        {
            selectionLock = enable;
        }

        void toggleUndoManager (const bool enable)
        {
            if (enable)
            {
                undoManagerInspector = std::make_unique<UndoManagerInspector> (undoManager);
                undoManagerInspector->setLookAndFeel (&inspectorLookAndFeel);
                undoManagerInspector->setVisible (true);
                toggle (false);
            }
        }

        void restoreStateFromProps()
        {
            setDraggingEnabled (settings->props->getBoolValue ("enableDragging", false));
            setSelectionMode (static_cast<SelectionMode> (settings->props->getIntValue ("inspectorSelectionMode", FOLLOWS_MOUSE)));
        }
    };
}
