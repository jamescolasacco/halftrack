#pragma once
#include "ValueControls.h"
#include <vector>

namespace halftrack
{
// The second window has its own native controls. Both sets dispatch to the same edit handlers.
class TransportBarMirror final : public juce::Component
{
public:
    template <typename Button, typename... Args>
    Button& button (Button& primary, Args&&... args)
    {
        auto& other = create<Button> (primary, std::forward<Args> (args)...);
        other.setButtonText (primary.getButtonText());
        other.setClickingTogglesState (primary.getClickingTogglesState());
        other.onClick = [&primary, &other, this]
        {
            if (primary.getClickingTogglesState()) primary.setToggleState (other.getToggleState(), juce::dontSendNotification);
            if (primary.onClick) primary.onClick();
            sync();
        };
        entries.back().sync = [&primary, &other]
        {
            other.setToggleState (primary.getToggleState(), juce::dontSendNotification);
            if constexpr (requires { other.setSampleRate (primary.getSampleRate()); })
                other.setSampleRate (primary.getSampleRate());
            else if (other.getButtonText() != primary.getButtonText())
                other.setButtonText (primary.getButtonText());
        };
        return other;
    }

    template <typename Field>
    Field& field (Field& primary)
    {
        auto& other = create<Field> (primary);
        other.setFont (primary.getFont()); other.setBorderSize (primary.getBorderSize());
        other.setJustificationType (primary.getJustificationType()); other.finestWithShift = primary.finestWithShift;
        other.onDragStart = primary.onDragStart; other.onDrag = primary.onDrag;
        other.onDragEnd = primary.onDragEnd; other.onReset = primary.onReset;
        other.onTextChange = [&other, &primary, this]
        {
            primary.setText (other.getText(), juce::dontSendNotification);
            if (primary.onTextChange) primary.onTextChange();
            sync();
        };
        entries.back().sync = [&primary, &other]
        {
            other.setEditable (primary.isEditableOnSingleClick(), primary.isEditableOnDoubleClick(), primary.doesLossOfFocusDiscardChanges());
            if (! other.isBeingEdited() && other.getText() != primary.getText())
                other.setText (primary.getText(), juce::dontSendNotification);
            if constexpr (requires { other.setAutomated (primary.isAutomated()); }) other.setAutomated (primary.isAutomated());
        };
        return other;
    }

    juce::ComboBox& choice (juce::ComboBox& primary)
    {
        auto& other = create<juce::ComboBox> (primary);
        for (int i = 0; i < primary.getNumItems(); ++i) other.addItem (primary.getItemText (i), primary.getItemId (i));
        other.setTextWhenNothingSelected (primary.getTextWhenNothingSelected());
        other.onChange = [&primary, &other, this]
        {
            primary.setSelectedId (other.getSelectedId(), juce::dontSendNotification);
            if (primary.onChange) primary.onChange();
            sync();
        };
        entries.back().sync = [&primary, &other]
        {
            primary.copyAllExplicitColoursTo (other);
            other.setSelectedId (primary.getSelectedId(), juce::dontSendNotification);
        };
        return other;
    }

    juce::Component* counterpart (const juce::Component& primary) const
    {
        for (const auto& entry : entries) if (entry.primary == &primary) return entry.control.get();
        return nullptr;
    }
    void sync()
    {
        for (auto& entry : entries)
        {
            entry.control->setEnabled (entry.primary->isEnabled());
            if (entry.sync) entry.sync();
        }
    }
private:
    struct Entry
    {
        juce::Component* primary;
        std::unique_ptr<juce::Component> control;
        std::function<void()> sync;
    };
    std::vector<Entry> entries;
    template <typename Control, typename... Args>
    Control& create (Control& primary, Args&&... args)
    {
        auto control = std::make_unique<Control> (std::forward<Args> (args)...);
        auto& other = *control;
        other.setName (primary.getName());
        other.setTitle (primary.getTitle().isEmpty() ? primary.getName() : primary.getTitle());
        other.setDescription (primary.getDescription()); other.setTooltip (primary.getTooltip());
        primary.copyAllExplicitColoursTo (other);
        other.getProperties().set ("midiMapTarget", primary.getProperties()["midiMapTarget"]);
        other.setWantsKeyboardFocus (primary.getWantsKeyboardFocus());
        other.setMouseClickGrabsKeyboardFocus (primary.getMouseClickGrabsKeyboardFocus());
        addAndMakeVisible (other);
        entries.push_back ({ &primary, std::move (control), {} });
        return other;
    }
};
}
