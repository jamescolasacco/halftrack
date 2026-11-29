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
        heading.setFont (juce::Font (juce::FontOptions (19.0f, juce::Font::bold)));
        body.setFont (juce::Font (juce::FontOptions (14.0f)));
        body.setJustificationType (juce::Justification::topLeft);
        for (auto* label : { &title, &heading, &body }) addAndMakeVisible (label);
        for (auto* button : { &close, &back, &forward, &home }) addAndMakeVisible (button);
        close.onClick = [this] { if (onClose) onClose(); };
        back.onClick = [this] { if (position > 0) { --position; showPage(); } };
        forward.onClick = [this] { if (position + 1 < history.size()) { ++position; showPage(); } };
        home.onClick = [this] { visit (0); };
        for (size_t i = 0; i < topics.size(); ++i)
        {
            auto& topic = topics[i];
            topic.setButtonText (pages[i + 1].name); topic.setName (pages[i + 1].name);
            addChildComponent (topic);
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
        heading.setBounds (8, 23, width - 16, 40);
        body.setBounds (8, 71, width - 16, history[position] == 0 ? 48 : 220);
        int y = body.getBottom() + 10;
        for (auto& topic : topics) { topic.setBounds (10, y, width - 20, 29); y += 34; }
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (themes::colour (0xff363636));
        g.setColour (themes::colour (0xff282828)); g.fillRect (0, 0, getWidth(), 17);
        g.setColour (themes::colour (0xff222222)); g.fillRect (4, 21, juce::jmax (0, getWidth() - 8), 43);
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
    struct Page { const char* name; const char* text; };
    inline static constexpr std::array<Page, 4> pages {{
        { "Halftrack Lessons", "Choose a lesson to try in your set." },
        { "Play a MIDI clip", "Select a MIDI track. In the browser, open Instruments and double-click a synth. Double-click an empty slot on that track to create a clip. Double-click in its note grid to add notes, then click the clip's launch button to hear them." },
        { "Record in Arrangement", "Choose an audio input in Audio Settings. Select an audio track, route the input to it, and arm the track. Open Arrangement View, position the playhead and start Arrangement recording. Press Stop to finish the take." },
        { "Mix with returns", "Select a track and raise send A to hear its reverb return. Adjust the return fader to set how much of the effect reaches Main. Lower the send to hear the dry track again." }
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
        resized();
    }
    HeaderButton close { "Close Help View", Action::close }, back { "Back", Action::back },
                 forward { "Forward", Action::forward }, home { "View All Lessons", Action::home };
    juce::Label title, heading, body;
    std::array<juce::TextButton, 3> topics;
    std::vector<size_t> history { 0 };
    size_t position = 0;
};
}
