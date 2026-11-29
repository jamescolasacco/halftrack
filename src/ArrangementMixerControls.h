#pragma once

#include "Theme.h"
#include "ValueControls.h"
#include <array>
#include <cmath>

namespace halftrack
{
// The strip's on-screen scale has its own graduation. The slider still stores decibels and
// Session still applies its existing gain law to the audio and automation.
class ArrangementFader : public ValueSlider
{
public:
    // Timeline headers keep their horizontal value field; both vertical mixer views use the meter.
    bool useMeterFader = false;

    void updateMeter (float left, float right, bool automation)
    {
        if (! useMeterFader || (left == peakL && right == peakR && automated == automation)) return;
        peakL = left; peakR = right; automated = automation; repaint();
    }

    juce::Rectangle<int> travel() const { return { 0, 3, getWidth(), juce::jmax (1, getHeight() - 7) }; }

    double valueToProportionOfLength (double db) override
    {
        if (! useMeterFader) return ValueSlider::valueToProportionOfLength (db);
        if (db <= marks.front().db) return 0;
        for (size_t i = 1; i < marks.size(); ++i)
            if (db <= marks[i].db)
                return juce::jmap (db, marks[i - 1].db, marks[i].db, marks[i - 1].steps, marks[i].steps) / 105.0;
        return 1;
    }

    double proportionOfLengthToValue (double unit) override
    {
        if (! useMeterFader) return ValueSlider::proportionOfLengthToValue (unit);
        if (unit <= 0) return getMinimum();
        const auto step = unit * 105.0;
        for (size_t i = 1; i < marks.size(); ++i)
            if (step <= marks[i].steps)
                return juce::jmap (step, marks[i - 1].steps, marks[i].steps, marks[i - 1].db, marks[i].db);
        return getMaximum();
    }

    void paint (juce::Graphics& g) override
    {
        if (! useMeterFader) { ValueSlider::paint (g); return; }
        const int h = getHeight(), width = getWidth(), meterX = width - 15;
        const auto row = [this] (double db) { return juce::roundToInt (getPositionOfValue (db)); };
        for (int db = 6; db >= -66; db -= 6)
        {
            g.setColour (themes::colour (db % 12 == 0 ? 0xff7e7e7e : 0xff616161));
            g.fillRect (meterX - 5, row (db), 3, 1);
        }
        g.setColour (themes::colour (0xff181818));
        g.fillRoundedRectangle ((float) meterX, 2.0f, 13.0f, (float) juce::jmax (1, h - 4), 2.0f);
        g.setColour (themes::colour (0xff3e3e3e)); g.fillRect (meterX + 6, 3, 1, juce::jmax (1, h - 6));
        for (int ch = 0; ch < 2; ++ch)
        {
            const float gain = ch == 0 ? peakL : peakR;
            if (gain <= 0) continue;
            const int top = row (20.0 * std::log10 (gain));
            const int depth = juce::jmax (0, h - 4 - top);
            g.setColour (themes::colour (gain >= 1.0f ? 0xfff16a57 : 0xff75c580));
            g.fillRect (meterX + 1 + ch * 6, top, 5, depth);
        }
        g.setColour (themes::colour (0xff868686)); g.fillRect (meterX + 1, row (0), 11, 1);
        g.setColour (themes::colour (0xff3e3e3e)); g.fillRect (meterX + 6, row (0), 1, 1);

        const float y = (float) row (getValue()) + 0.5f;
        juce::Path thumb; thumb.addTriangle ((float) meterX - 12.0f, y - 6.5f, (float) meterX - 12.0f, y + 6.5f, (float) meterX - 0.5f, y);
        g.saveState(); g.reduceClipRegion (0, 2, width, juce::jmax (1, h - 4));
        g.setColour (automated ? findColour (juce::Slider::thumbColourId) : themes::colour (0xffb5b5b5));
        g.fillPath (thumb); g.restoreState();
    }

private:
    struct Mark { double db, steps; };
    // Pixel distances from the bottom marker in the measured 105-pixel travel, including
    // the alternating 6 dB ticks and the observed midpoint above unity.
    static constexpr std::array<Mark, 15> marks {{
        { -70, 0 }, { -66, 1 }, { -60, 6 }, { -54, 11 }, { -48, 18 }, { -42, 25 }, { -36, 33 },
        { -30, 42 }, { -24, 53 }, { -18, 63 }, { -12, 73 }, { -6, 84 }, { 0, 94 }, { 3, 100 }, { 6, 105 }
    }};
    float peakL = 0, peakR = 0;
    bool automated = false;
};

class ArrangementKnob : public ValueSlider
{
public:
    using ValueSlider::ValueSlider;
    enum class Face { standard, pan, send, cue };
    Face face = Face::standard;
    juce::String sendLetter;

    void paint (juce::Graphics& g) override
    {
        if (face == Face::standard) { ValueSlider::paint (g); return; }
        const bool pan = face == Face::pan;
        const float scale = juce::jmin (getWidth() / 27.0f, getHeight() / (pan ? 33.0f : 32.0f));
        if (scale <= 0) return;
        g.addTransform (juce::AffineTransform::scale (scale).translated ((getWidth() - 27.0f * scale) * 0.5f, 0));
        const float x = 13.5f, y = pan ? 20.5f : 14.5f, radius = 12.0f;
        const auto angleLimit = juce::MathConstants<float>::pi * 5.0f / 6.0f;
        const float unit = (float) valueToProportionOfLength (getValue());
        const float angle = juce::jmap (unit, -angleLimit, angleLimit);
        const auto activeColour = themes::colour (face == Face::cue ? 0xff3c6ab6 : 0xff03c3d5);
        const auto arc = [&] (float from, float to, juce::Colour colour)
        {
            juce::Path path; path.addCentredArc (x, y, radius, radius, 0, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (colour); g.strokePath (path, juce::PathStrokeType (2.1f));
        };
        arc (-angleLimit, angleLimit, themes::colour (0xff111111));
        const float origin = pan ? 0 : -angleLimit;
        if (std::abs (angle - origin) > 0.001f) arc (origin, angle, activeColour);
        if (pan)
        {
            juce::Path detent; detent.addTriangle (10, 2, 17, 2, x, 6);
            g.setColour (std::abs (angle) < 0.001f ? themes::colour (0xff111111) : activeColour); g.fillPath (detent);
        }
        g.setColour (themes::colour (0xff181818));
        const juce::Point<float> end { x + radius * std::sin (angle), y - radius * std::cos (angle) };
        g.drawLine (x, y, end.x, end.y, 2.0f); g.fillEllipse (x - 1, y - 1, 2, 2);
        g.setColour (themes::colour (0xffb5b5b5));
        if (face == Face::send)
        {
            g.setFont (juce::Font (juce::FontOptions (9.0f)));
            g.drawText (sendLetter, 8, 22, 11, 10, juce::Justification::centred, false);
        }
        else if (face == Face::cue)
        {
            juce::Path phones; phones.addCentredArc (x, 26.5f, 3.0f, 3.2f, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
            g.strokePath (phones, juce::PathStrokeType (1));
            g.fillRoundedRectangle (10, 26, 1.7f, 3.2f, .5f); g.fillRoundedRectangle (15.3f, 26, 1.7f, 3.2f, .5f);
        }
    }
};
}
