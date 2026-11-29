#pragma once
#include "Theme.h"
#include <cmath>
#include <juce_gui_basics/juce_gui_basics.h>

namespace halftrack
{
// Each window independently abbreviates its sample rate at compact toolbar widths.
class SampleRateButton final : public juce::TextButton
{
public:
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        g.fillAll (themes::colour (0xff2a2a2a));
        const auto face = findColour (buttonColourId);
        g.setColour (down ? face.darker (.1f) : over ? face.brighter (.14f) : face);
        g.fillRect (getLocalBounds().reduced (1));
        g.setColour (findColour (textColourOffId));
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawFittedText (getButtonText(), getLocalBounds().reduced (1), juce::Justification::centred, 1);
    }
    double getSampleRate() const { return rate; }
    void setSampleRate (double newRate)
    {
        if (rate == newRate) return;
        rate = newRate;
        updateCaption();
    }
    void resized() override { juce::TextButton::resized(); updateCaption(); }
    void mouseDown (const juce::MouseEvent& event) override
    {
        if (! event.mods.isPopupMenu()) juce::TextButton::mouseDown (event);
    }
    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (! event.mods.isPopupMenu()) juce::TextButton::mouseDrag (event);
    }

private:
    double rate = 44100.0;
    void updateCaption()
    {
        const auto caption = juce::String (rate / 1000.0, std::fmod (rate, 1000.0) == 0.0 ? 0 : 1)
                             + (getWidth() < 40 ? "" : " kHz");
        setButtonText (caption);
        setTitle (caption);
    }
};

// Paint the small control-bar symbols independently of their accessible button names.
class ControlBarButton final : public juce::TextButton
{
public:
    enum class Icon { browser, session, arrangement, follow, capture, punchIn, loop, punchOut,
                      metronome, arrowDown, keyboard, returnToArrangement };
    ControlBarButton (const juce::String& name, Icon shape) : juce::TextButton (name), icon (shape) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool view = icon == Icon::browser || icon == Icon::session || icon == Icon::arrangement;
        const bool on = getToggleState();
        const auto face = themes::colour (0xff363636), accent = themes::colour (0xffffad56);
        if (! view || over || down)
        {
            g.setColour (on && ! view ? accent : (over || down ? face.brighter (.12f) : face));
            g.fillRect (getLocalBounds().reduced (1));
        }
        auto ink = view && on ? accent : (on && ! view ? themes::colour (0xff171717) : themes::colour (0xffb5b5b5));
        g.setColour (isEnabled() ? ink : ink.withMultipliedAlpha (.44f));
        g.addTransform (juce::AffineTransform::translation (getWidth() * .5f, getHeight() * .5f));
        const auto stroke = [&g] (juce::Point<float> a, juce::Point<float> b)
        { g.drawLine ({ a, b }, 1.2f); };
        juce::Path p;
        switch (icon)
        {
            case Icon::browser:
                g.fillRect (-8, -6, 4, 12); g.fillRect (-2, -6, 8, 12); break;
            case Icon::session:
                for (int x : { -6, -1, 4 }) g.fillRect (x, -6, 2, 12);
                break;
            case Icon::arrangement:
                for (int y : { -6, -1, 4 }) g.fillRect (-6, y, 12, 2);
                break;
            case Icon::follow:
                g.fillRect (-8, -1, 5, 2); p.addTriangle (-4, -4, 1, 0, -4, 4); g.fillPath (p);
                for (int x : { 2, 5, 8 }) g.fillRect (x, 0, 1, 1);
                break;
            case Icon::capture:
                for (const float x : { -4.f, 4.f }) for (const float y : { -4.f, 4.f })
                {
                    stroke ({x,y}, {x * .4f,y}); stroke ({x,y}, {x,y * .4f});
                }
                break;
            case Icon::punchIn: case Icon::punchOut:
            {
                const float side = icon == Icon::punchIn ? 1.f : -1.f;
                p.startNewSubPath (-7 * side, -3); p.lineTo (-2 * side, -3);
                p.lineTo (2 * side, 3); p.lineTo (7 * side, 3);
                g.strokePath (p, juce::PathStrokeType (1.2f)); break;
            }
            case Icon::loop:
                g.drawRoundedRectangle (-6,-4,12,7,1.8f,1.f);
                p.addTriangle (-1, 3, 3, 0, 3, 6); g.fillPath (p); break;
            case Icon::metronome:
                g.drawEllipse (-8,-3,6,6,1.f); g.fillEllipse (1,-3,6,6); break;
            case Icon::arrowDown:
                p.addTriangle (-3,-1.5f,3,-1.5f,0,2); g.fillPath (p); break;
            case Icon::keyboard:
                g.drawRect (-6,-5,12,10,1);
                for (int x : { -4, -1, 2 }) g.fillRect (x,-5,2,6);
                break;
            case Icon::returnToArrangement:
                p.addTriangle (-7, -4, -2, 0, -7, 4); g.fillPath (p);
                for (const int y : { -4, 0, 4 }) g.fillRect (0, y, 6, 1);
                break;
        }
    }

private:
    Icon icon;
};
}
