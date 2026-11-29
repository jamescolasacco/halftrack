#pragma once

#include "Theme.h"
#include <array>
#include <functional>
#include <vector>

namespace halftrack
{
class HelpView final : public juce::Component
{
public:
    static constexpr int preferredWidth = 276;
    std::function<void()> onClose;

    HelpView()
    {
        setName ("Halftrack Lessons"); setTitle ("Halftrack Lessons"); setWantsKeyboardFocus (true);
        title.setText ("Halftrack Lessons", juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        heading.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        for (auto* label : { &heading, &body, &footer })
        {
            label->setBorderSize (juce::BorderSize<int> (0));
            label->setJustificationType (juce::Justification::topLeft);
            label->setMinimumHorizontalScale (1.0f);
            pageContent.addAndMakeVisible (label);
        }
        for (auto* label : { &body, &footer }) label->setFont (juce::Font (juce::FontOptions (13.0f)));
        footer.setText ("Keep this panel open while you work through a lesson. Use Back to return to the list, or choose View All Lessons in the header."
                        "\n\nAfter closing the panel, choose Help View from the View menu to reopen it.", juce::dontSendNotification);
        addAndMakeVisible (title); addAndMakeVisible (reader);
        reader.setName ("Lesson content"); reader.setScrollBarThickness (6);
        reader.setScrollBarsShown (true, false); reader.setViewedComponent (&pageContent, false);
        for (auto* button : { &close, &back, &forward, &home }) addAndMakeVisible (button);
        close.onClick = [this] { if (onClose) onClose(); };
        back.onClick = [this] { if (position > 0) { --position; showPage(); } };
        forward.onClick = [this] { if (position + 1 < history.size()) { ++position; showPage(); } };
        home.onClick = [this] { visit (0); };
        for (size_t i = 0; i < topics.size(); ++i)
        {
            auto& topic = topics[i];
            topic.setButtonText (pages[i + 1].name); topic.setName (pages[i + 1].name);
            pageContent.addChildComponent (topic);
            topic.onClick = [this, i] { visit (i + 1); };
        }
        showPage();
    }

    void resized() override
    {
        const int width = getWidth();
        close.setBounds (2, 1, 15, 15); title.setBounds (19, 0, width - 72, 17);
        back.setBounds (width - 51, 1, 15, 15); forward.setBounds (width - 34, 1, 15, 15);
        home.setBounds (width - 17, 1, 15, 15);
        reader.setBounds (0, 17, width, juce::jmax (0, getHeight() - 17));
        const bool index = history[position] == 0;
        const int contentHeight = index ? 752 : 280;
        const int available = width - (contentHeight > reader.getHeight() ? reader.getScrollBarThickness() : 0);
        pageContent.setSize (juce::jmax (1, available), juce::jmax (contentHeight, reader.getHeight()));
        const int textWidth = juce::jmax (1, available - 16);
        heading.setBounds (4, 4, textWidth, 20);
        body.setBounds (4, 36, textWidth, index ? 65 : 200);
        for (size_t i = 0; i < topics.size(); ++i)
            topics[i].setBounds (4, 106 + (int) i * 61, textWidth, 40);
        footer.setBounds (4, 617, textWidth, 133);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (themes::colour (0xff363636));
        g.setColour (themes::colour (0xff282828)); g.fillRect (0, 0, getWidth(), 17);
    }

private:
    enum class Action { close, back, forward, home };
    class HeaderButton final : public juce::Button
    {
    public:
        HeaderButton (const char* name, Action a) : juce::Button (name), action (a) { setTooltip (name); }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (1.5f);
            g.setColour (themes::colour (down || over ? 0xff737373 : 0xff515151)); g.fillEllipse (r);
            g.setColour (themes::colour (isEnabled() ? 0xff131313 : 0xff393939));
            const auto x = r.getCentreX(), y = r.getCentreY();
            if (action == Action::close)
            {
                g.drawLine (x - 2.4f, y - 2.4f, x + 2.4f, y + 2.4f, 1.1f);
                g.drawLine (x + 2.4f, y - 2.4f, x - 2.4f, y + 2.4f, 1.1f);
            }
            else if (action == Action::home)
                for (int offset : { -2, 0, 2 }) g.drawHorizontalLine (juce::roundToInt (y) + offset, x - 2.5f, x + 2.5f);
            else
            {
                const float direction = action == Action::back ? -1.0f : 1.0f;
                juce::Path arrow; arrow.addTriangle (x + 2.5f * direction, y, x - 2.0f * direction, y - 3.0f, x - 2.0f * direction, y + 3.0f);
                g.fillPath (arrow);
            }
        }
    private:
        Action action;
    };
    class TopicButton final : public juce::Button
    {
    public:
        TopicButton() : juce::Button ({}) {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            g.fillAll (themes::colour (over || down ? 0xff2c2c2c : 0xff202020));
            g.setColour (themes::colour (0xffeeeeee));
            g.setFont (juce::Font (juce::FontOptions (17.0f, juce::Font::bold)));
            g.drawText (getButtonText(), getLocalBounds().reduced (12, 0), juce::Justification::centredLeft, true);
        }
    };
    class PageContent final : public juce::Component
    {
    public:
        bool index = true;
        void paint (juce::Graphics& g) override
        {
            if (index)
            {
                g.setColour (themes::colour (0xff141414));
                g.fillRect (4, 611, juce::jmax (0, getWidth() - 16), 1);
            }
        }
    };
    struct Page { const char* name; const char* text; };
    inline static constexpr std::array<Page, 9> pages {{
        { "Welcome to Halftrack!", "Choose a lesson and try its steps in the set you have open. Use the arrows above to revisit a page." },
        { "Explore Halftrack", "Session View holds clips in a grid. Arrangement View places them on a timeline. Press Tab to switch views. Select a track to see its devices in the lower panel." },
        { "Recording Audio", "Open Audio Settings and choose an input device. On an audio track, select the input channel and arm the track. In Arrangement View, position the playhead and start Arrangement recording. Press Stop to finish the take." },
        { "Creating Beats", "Load a Drum Sampler on a MIDI track and drop a sample onto a pad. Double-click a Session slot to create a clip. Draw notes on the pad’s pitch, then launch the clip to hear the pattern." },
        { "Playing Software Instruments", "Drop an instrument on an empty MIDI track. Double-click a slot to create a clip, then double-click in the piano roll to draw notes. Click the clip’s launch triangle to play it." },
        { "Working with MIDI Effects", "Load an instrument on a MIDI track. Choose an arpeggiator from MIDI Effects and place it before the instrument. Draw a chord, launch the clip and change the rate while it plays." },
        { "Browsing Sounds", "Open the Browser and choose Sounds to find instrument presets. Double-click a sound to load it on the selected MIDI track. Use the Search field to narrow the list." },
        { "Audio I/O", "Select your device in Audio Settings. Choose Audio From on the track you want to record. On Main, choose Main Out for playback. A separate Cue Out lets you listen to previews or cued tracks on a different output." },
        { "MIDI Controllers", "Enable your controller’s MIDI input in Settings. On a MIDI track, select its input port and arm the track. Load an instrument and play a note. To assign a control, enter MIDI Map Mode and select the control before moving a knob on your controller." }
    }};
    void visit (size_t next)
    {
        if (history[position] == next) return;
        history.resize (position + 1); history.push_back (next); ++position; showPage();
    }
    void showPage()
    {
        const auto page = history[position];
        heading.setText (pages[page].name, juce::dontSendNotification); body.setText (pages[page].text, juce::dontSendNotification);
        back.setEnabled (position != 0); forward.setEnabled (position + 1 < history.size());
        for (auto& topic : topics) topic.setVisible (page == 0);
        footer.setVisible (page == 0); pageContent.index = page == 0;
        pageContent.repaint(); resized(); reader.setViewPosition (0, 0);
    }
    HeaderButton close { "Close Help View", Action::close }, back { "Back", Action::back },
                 forward { "Forward", Action::forward }, home { "View All Lessons", Action::home };
    PageContent pageContent;
    juce::Viewport reader;
    juce::Label title, heading, body, footer;
    std::array<TopicButton, pages.size() - 1> topics;
    std::vector<size_t> history { 0 };
    size_t position = 0;
};
}
