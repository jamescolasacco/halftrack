#pragma once

#include "Theme.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>

namespace halftrack
{
enum class BrowserContentType { device, groove, midiClip, preset, sample, set, midiFile };
constexpr unsigned contentFlag (BrowserContentType type) { return 1u << static_cast<unsigned> (type); }

// Fixed-height tags wrap across the available width of the browser's content pane.
class BrowserFilterPanel final : public juce::Component
{
public:
    struct Tag { const char* name; int width; BrowserContentType type; };
    static constexpr std::array<Tag, 7> tags {{
        { "Device", 39, BrowserContentType::device }, { "Groove", 41, BrowserContentType::groove },
        { "MIDI Clip", 50, BrowserContentType::midiClip }, { "MIDI File", 48, BrowserContentType::midiFile },
        { "Preset", 39, BrowserContentType::preset },
        { "Sample", 42, BrowserContentType::sample }, { "Set", 23, BrowserContentType::set }
    }};
    BrowserFilterPanel()
    {
        setName ("Filters");
        heading.setName ("Content"); heading.setButtonText ("Content"); addAndMakeVisible (heading);
        heading.onClick = [this] { expanded = ! expanded; if (onFold) onFold(); };
        for (size_t i = 0; i < controls.size(); ++i)
        {
            const auto tag = tags[i];
            auto& control = controls[i];
            control.setName (tag.name); control.setButtonText (tag.name); control.setClickingTogglesState (false);
            control.press = [this, tag] (const juce::ModifierKeys& keys) { if (onTag) onTag (tag.type, keys.isCommandDown()); };
            addChildComponent (control);
        }
    }
    void sync (unsigned available, unsigned selected)
    {
        shown = available | selected;
        heading.setToggleState (expanded, juce::dontSendNotification);
        for (size_t i = 0; i < controls.size(); ++i)
        {
            const auto flag = contentFlag (tags[i].type);
            controls[i].setVisible (expanded && (shown & flag) != 0);
            controls[i].setToggleState ((selected & flag) != 0, juce::dontSendNotification);
        }
    }
    int layoutForWidth (int width)
    {
        heading.setBounds (0, 0, width, 19);
        if (! expanded || shown == 0) return 20;
        int x = 4, y = 21;
        for (size_t i = 0; i < controls.size(); ++i)
        {
            if ((shown & contentFlag (tags[i].type)) == 0) continue;
            if (x > 4 && x + tags[i].width > width - 3) { x = 4; y += 16; }
            controls[i].setBounds (x, y, juce::jlimit (0, tags[i].width, width - x), 13);
            x += tags[i].width + 3;
        }
        return y + 17;
    }
    std::function<void(BrowserContentType, bool)> onTag;
    std::function<void()> onFold;
    bool expanded = true;
private:
    class TagButton : public juce::ToggleButton
    {
    public:
        std::function<void (const juce::ModifierKeys&)> press;
        void clicked (const juce::ModifierKeys& keys) override { if (press) press (keys); }
        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            g.fillAll (themes::colour (getToggleState() ? 0xffb0ddeb : over ? 0xff484848 : 0xff242424));
            g.setColour (themes::colour (getToggleState() ? 0xff171717 : 0xffb5b5b5));
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (2, 0), juce::Justification::centred, 1);
        }
    };
    class Heading : public juce::ToggleButton
    {
        void paintButton (juce::Graphics& g, bool, bool) override
        {
            g.setColour (themes::colour (0xffb5b5b5));
            g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
            g.drawText ("Content", 4, 0, 44, getHeight(), juce::Justification::centredLeft);
            juce::Path arrow;
            if (getToggleState()) arrow.addTriangle (48, 8, 53, 8, 50.5f, 11.5f);
            else arrow.addTriangle (49, 6, 49, 12, 52.5f, 9);
            g.fillPath (arrow);
        }
    } heading;
    std::array<TagButton, tags.size()> controls;
    unsigned shown = 0;
};

class BrowserFilterHeaderButton final : public juce::TextButton
{
public:
    explicit BrowserFilterHeaderButton (bool opensMenu)
        : juce::TextButton (opensMenu ? "Filter View Menu" : "Show Filter View"), menu (opensMenu) {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto centre = getLocalBounds().toFloat().getCentre();
        juce::Path glyph;
        if (menu) glyph.addTriangle (centre.x - 3.5f, centre.y - 2, centre.x + 3.5f, centre.y - 2, centre.x, centre.y + 2.5f);
        else
        {
            g.setColour (themes::colour (getToggleState() ? 0xffffad56 : over ? 0xff484848 : 0xff363636));
            g.fillRect (getLocalBounds().reduced (1));
            for (int i = 0; i < 3; ++i) glyph.addRectangle (centre.x - 4 + i, centre.y - 3 + i * 2, 8.0f - i * 2, 1.0f);
        }
        g.setColour (themes::colour (! menu && getToggleState() ? 0xff171717 : 0xffb5b5b5));
        g.fillPath (glyph);
    }
private:
    bool menu;
};
}
