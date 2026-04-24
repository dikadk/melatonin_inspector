# Custom Properties Panel - Implementation Plan

## Overview
Add a new "Custom Properties" panel to the Melatonin Inspector that displays a component's `NamedValueSet` properties obtained via `Component::getProperties()`. The panel should only be visible when at least one custom property is set.

## Current Architecture Analysis

### Existing Structure
The inspector currently has the following panels:
1. **BOX MODEL** - Shows component dimensions and layout (`box_model.h`)
2. **PREVIEW** - Shows component preview (`preview.h`)
3. **COLORS** - Shows JUCE color properties that start with "jcclr_" (`color_picker.h`)
4. **ACCESSIBILITY** - Shows accessibility information (`accesibility.h`)
5. **PROPERTIES** - Shows standard component properties like Name, Class, Enabled, etc. (`properties.h`)

### How Properties Currently Work

#### ComponentModel (component_model.h)
- Lines 242-250: The model already extracts properties from `component->getProperties()`
- Properties are split into two categories:
  - **colors**: Properties with names starting with "jcclr_" (JUCE color properties)
  - **namedProperties**: All other custom properties
- These are stored in `std::vector<NamedProperty> namedProperties` and `std::vector<NamedProperty> colors`

#### Properties Panel (properties.h)
- Currently displays standard component properties (Name, Class, Visible, Enabled, etc.)
- Lines 89-109: It **ALREADY** displays custom properties from `model.namedProperties`!
- However, it filters out certain properties using `propertiesToIgnore` (lines 10-17):
  - Performance timing properties (timing1, timing2, timing3, timingMax)
  - Padding properties (paddingLeft, paddingRight, paddingTop, paddingBottom)

#### Current Property Display Logic
The existing Properties panel shows:
1. Class and Name at the top
2. Custom properties from `model.namedProperties` (lines 89-109)
3. Button-specific properties if the component is a Button
4. Standard component flags (Visible, Enabled, Alpha, etc.)

### Key Finding
**The inspector ALREADY displays custom properties in the existing "PROPERTIES" panel!** Custom properties are shown mixed in with standard component properties.

## Proposed Solution

### Option A: Separate Custom Properties Panel (Recommended)
Create a new dedicated panel specifically for custom properties, keeping the existing Properties panel for standard JUCE component properties only.

**Benefits:**
- Clear separation between standard JUCE properties and user-defined custom properties
- Only shows when custom properties exist (conditional visibility)
- Better organization and discoverability
- Follows the existing pattern used for Colors (which are also custom properties)

**Changes Required:**
1. Create new `custom_properties.h` component
2. Modify `properties.h` to remove custom property display logic
3. Update `inspector_component.h` to add the new panel
4. Update `ComponentModel` to keep the existing structure (no changes needed)

### Option B: Enhanced Existing Properties Panel
Keep everything in the existing Properties panel but add better visual separation (section headers) for custom properties.

**Benefits:**
- Minimal code changes
- Everything in one place

**Drawbacks:**
- Less clear separation
- Panel always visible even without custom properties
- More cluttered interface

## Recommended Implementation: Option A

### Step 1: Create CustomProperties Component
**File:** `melatonin/components/custom_properties.h`

```cpp
#pragma once
#include "melatonin_inspector/melatonin/component_model.h"

namespace melatonin
{
    class CustomProperties : public juce::Component, private ComponentModel::Listener
    {
    public:
        explicit CustomProperties (ComponentModel& _model) : model (_model)
        {
            reset();
            addAndMakeVisible (&panel);
            model.addListener (*this);
        }

        ~CustomProperties() override
        {
            model.removeListener (*this);
        }

        void resized() override
        {
            panel.setBounds (getLocalBounds().withTrimmedTop (padding));
        }

        void reset()
        {
            updateProperties();
            resized();
        }

        // Check if there are any custom properties to display
        [[nodiscard]] bool hasCustomProperties() const
        {
            return !model.namedProperties.empty();
        }

    private:
        ComponentModel& model;
        juce::PropertyPanel panel { "CustomProperties" };
        int padding = 3;

        void componentModelChanged (ComponentModel&) override
        {
            updateProperties();
        }

        void updateProperties()
        {
            panel.clear();

            if (!model.getSelectedComponent())
                return;

            auto props = createPropertyComponents();
            for (auto* p : props)
            {
                p->setLookAndFeel (&getLookAndFeel());
            }
            panel.addProperties (props, padding);

            resized();
        }

        [[nodiscard]] juce::Array<juce::PropertyComponent*> createPropertyComponents() const
        {
            juce::Array<juce::PropertyComponent*> props;

            // Display all custom properties from namedProperties
            for (auto& nv : model.namedProperties)
            {
                if (nv.value.getValue().isBool())
                {
                    props.add (new juce::BooleanPropertyComponent (nv.value, nv.name, ""));
                }
                else if (nv.value.getValue().isInt64() && nv.name.getLastCharacters (2) == "At")
                {
                    // Handle timestamp properties specially
                    auto datetime = juce::Value (juce::Time (nv.value.getValue()).toString (false, true, true, true));
                    auto datetimeProp = new juce::TextPropertyComponent (datetime, nv.name, 200, false, false);
                    datetimeProp->setEnabled (false);
                    props.add (datetimeProp);
                }
                else
                {
                    const auto value = nv.value.getValue().isObject()
                                           ? juce::Value (nv.value.getValue().toString())
                                           : nv.value;
                    auto customProperty = new juce::TextPropertyComponent (value, nv.name, 200, false);
                    customProperty->getProperties().set ("isUserProperty", true);
                    props.add (customProperty);
                }
            }

            return props;
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CustomProperties)
    };
}
```

### Step 2: Update Properties Component
**File:** `melatonin/components/properties.h`

Remove the custom properties display logic (lines 89-109) from the `createPropertyComponents()` method, keeping only standard JUCE properties.

**Remove this section:**
```cpp
// Then prioritize model properties
for (auto& nv : model.namedProperties)
{
    if (nv.value.getValue().isBool())
        props.add (new juce::BooleanPropertyComponent (nv.value, nv.name, ""));
    else if (nv.value.getValue().isInt64() && nv.name.getLastCharacters (2) == "At")
    {
        auto datetime = juce::Value (juce::Time (nv.value.getValue()).toString (false, true, true, true));
        auto datetimeProp = new juce::TextPropertyComponent (datetime, nv.name, 200, false, false);
        datetimeProp->setEnabled (false);
        props.add (datetimeProp);
    }
    else if (!propertiesToIgnore.contains (nv.name))
    {
        const auto value = nv.value.getValue().isObject()
                               ? juce::Value (nv.value.getValue().toString())
                               : nv.value;
        auto customProperty = new juce::TextPropertyComponent (value, nv.name, 200, false);
        customProperty->getProperties().set ("isUserProperty", true);
        props.add (customProperty);
    }
}
```

### Step 3: Update InspectorComponent
**File:** `melatonin/inspector_component.h`

#### 3.1 Add Include (after line 10)
```cpp
#include "melatonin_inspector/melatonin/components/custom_properties.h"
```

#### 3.2 Add Component Members (around line 427, after accessibility)
```cpp
CustomProperties customProperties { model };
CollapsablePanel customPropertiesPanel { "CUSTOM PROPERTIES", &customProperties, false };
```

#### 3.3 Add to Constructor (around line 46)
```cpp
addChildComponent (customProperties);
addAndMakeVisible (customPropertiesPanel);
```

#### 3.4 Update toggle() Method (around line 379)
Add visibility control for the new panel:
```cpp
customPropertiesPanel.setVisible (nowEnabled);
```

#### 3.5 Update resized() Method (around line 287)
Add layout logic for the new panel. Insert before `propertiesPanel`:
```cpp
// Custom Properties Panel - only show if there are custom properties
if (customProperties.hasCustomProperties())
{
    customPropertiesPanel.setBounds (mainCol.removeFromTop (32));
    int customPropsHeight = customProperties.isVisible() ? calculateCustomPropertiesHeight() : 0;
    customProperties.setBounds (mainCol.removeFromTop (customPropsHeight).withTrimmedLeft (32));
}
else
{
    customPropertiesPanel.setVisible (false);
    customProperties.setVisible (false);
}
```

#### 3.6 Add Helper Method
```cpp
[[nodiscard]] int calculateCustomPropertiesHeight() const
{
    // Each property is approximately 24 pixels tall + padding
    int numProperties = static_cast<int>(model.namedProperties.size());
    return numProperties > 0 ? (numProperties * 24 + 6) : 0;
}
```

#### 3.7 Update displayComponentInfo() Method (around line 356)
Add reset for custom properties:
```cpp
customProperties.reset();
```

### Step 4: Update ComponentModel (Optional Refinement)
No changes strictly required, but could add a helper method:

```cpp
[[nodiscard]] bool hasCustomProperties() const
{
    return !namedProperties.empty();
}
```

## Panel Visibility Logic

The CustomProperties panel should be:
- **Hidden** when no custom properties exist (`hasCustomProperties()` returns false)
- **Visible but collapsible** when custom properties exist
- **Respect user's collapse/expand preference** (handled by CollapsablePanel automatically)

Implementation:
```cpp
if (customProperties.hasCustomProperties())
{
    customPropertiesPanel.setVisible (true);
    // Panel can be expanded/collapsed by user
}
else
{
    customPropertiesPanel.setVisible (false);
    customProperties.setVisible (false);
}
```

## Testing Considerations

### Test Cases
1. **No Custom Properties**: Panel should be completely hidden
2. **With Custom Properties**: Panel should appear with correct properties
3. **Property Types**: Test with various property types:
   - String properties
   - Integer properties
   - Boolean properties
   - Double properties
   - Timestamp properties (names ending in "At")
   - Object properties
4. **Dynamic Updates**: Properties added/removed at runtime should update the panel
5. **Collapse/Expand**: User's panel state should be persisted via InspectorSettings
6. **Mixed Properties**: Components with both standard and custom properties

### Example Test Component
```cpp
class TestComponent : public juce::Component
{
public:
    TestComponent()
    {
        getProperties().set ("customString", "Hello World");
        getProperties().set ("customInt", 42);
        getProperties().set ("customBool", true);
        getProperties().set ("customDouble", 3.14159);
        getProperties().set ("timestampAt", juce::Time::currentTimeMillis());
    }
};
```

## Visual Design

The CustomProperties panel should:
- Follow the same visual style as other panels (COLORS, PROPERTIES, etc.)
- Use the disclosure triangle from CollapsablePanel
- Display properties in a PropertyPanel (consistent with existing Properties panel)
- Use the inspector's LookAndFeel for consistent theming
- Show properties with appropriate editors based on type:
  - Text fields for strings and numbers
  - Checkboxes for booleans
  - Read-only fields for timestamps

## Benefits of This Approach

1. **Separation of Concerns**: Standard JUCE properties vs user-defined custom properties
2. **Conditional Visibility**: Only appears when relevant
3. **Consistency**: Follows existing patterns in the codebase
4. **Maintainability**: Easy to modify custom property display without affecting standard properties
5. **Discoverability**: Users can clearly see which properties they've added
6. **Minimal Code Changes**: Reuses existing infrastructure (ComponentModel, CollapsablePanel, PropertyPanel)

## Alternative Considerations

### Performance Timing Properties
Currently filtered out by Properties panel's `propertiesToIgnore` list:
- timing1, timing2, timing3, timingMax
- These are used by the Preview panel for performance metrics
- Should remain hidden from both Properties and CustomProperties panels

### Color Properties (jcclr_*)
Already handled by the Colors panel:
- Properties starting with "jcclr_" are separated into `model.colors`
- Displayed in the ColorPicker component
- Should NOT appear in CustomProperties panel

### Padding Properties
Currently filtered out:
- paddingLeft, paddingRight, paddingTop, paddingBottom
- Used by BoxModel panel
- Should remain hidden from CustomProperties panel

**Recommendation**: CustomProperties should only display properties in `model.namedProperties`, which already excludes colors and timing. We should also filter out padding properties.

## Implementation Order

1. ✅ **Analyze** existing codebase (DONE)
2. **Create** `custom_properties.h` component
3. **Update** `properties.h` to remove custom property display
4. **Update** `inspector_component.h` to integrate new panel
5. **Test** with various property types
6. **Refine** layout and sizing
7. **Document** in README if needed

## Files to Modify

1. `melatonin/components/custom_properties.h` - NEW FILE
2. `melatonin/components/properties.h` - MODIFY (remove custom props display)
3. `melatonin/inspector_component.h` - MODIFY (add new panel)
4. `melatonin/component_model.h` - OPTIONAL (add helper method)

## Estimated Complexity

- **Low-Medium**: Most infrastructure already exists
- **Reuses**: ComponentModel, CollapsablePanel, PropertyPanel patterns
- **Main Work**: Creating new component and updating inspector layout
- **Lines of Code**: ~150 new lines, ~20 lines removed, ~40 lines modified

## Notes

- The existing ComponentModel already separates custom properties into `namedProperties` vector
- The CollapsablePanel already handles persistence of panel state
- The PropertyPanel already handles different property types
- Most work is in layout integration and conditional visibility logic
