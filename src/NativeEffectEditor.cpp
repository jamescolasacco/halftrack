#include "NativeEffects.h"
#include "ValueControls.h"
#include "Theme.h"
#include "Racks.h"
#include "Tuner.h"
#include "Spectrum.h"
#include "MidiMonitor.h"
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <complex>
#include <optional>
#if HALFTRACK_TESTS_ENABLED
#include <iostream>
#include <stdexcept>
#endif
namespace halftrack
{
namespace
{
const std::array<float, 128>& noiseDisplayKnots()
{
    // The display interpolates a frequency table. The audio control computes
    // its exponential continuously, so formatting the audio value changes some labels.
    static const auto knots = []
    {
        std::array<float, 128> values;
        constexpr auto log1100 = std::bit_cast<float> (std::uint32_t { 0x40e0191d });
        for (size_t i = 0; i < values.size(); ++i)
        {
            const float argument = (static_cast<float> (i) * log1100) * (1.0f / 127.0f);
            const float fraction = static_cast<float> (std::exp (static_cast<double> (argument)) - 1.0) / 1099.0f;
            const float scaled = std::fma (21980.0f, fraction, 0.0f);
            values[i] = 20.0f + scaled;
        }
        return values;
    }();
    return knots;
}

juce::String noiseColorText (double hz)
{
    if (! std::isfinite (hz)) return {};
    const auto& knots = noiseDisplayKnots();
    const float position = noise::positionFromColor (static_cast<float> (hz));
    const float scalar = position < .5f ? position * 128.0f : std::fma (position - .5f, 126.0f, 64.0f);
    const auto index = static_cast<size_t> (scalar);
    const float weight = scalar - static_cast<float> (index);
    const float display = weight == 0.0f ? knots[index] : std::fma (knots[index + 1], weight, (1.0f - weight) * knots[index]);
    if (display < 999.5f) return juce::String::formatted ("%3.0f Hz", static_cast<double> (display));
    return juce::String::formatted ("%.1f kHz", static_cast<double> (display * .001f));
}

double noiseColorFromText (const juce::String& text, double fallback)
{
    auto number = text.trim();
    const bool kilohertz = number.endsWithIgnoreCase ("kHz");
    if (kilohertz || number.endsWithIgnoreCase ("Hz"))
        number = number.dropLastCharacters (kilohertz ? 3 : 2).trimEnd();
    const auto string = number.toStdString();
    char* end = nullptr;
    const auto frequency = std::strtod (string.c_str(), &end) * (kilohertz ? 1000.0 : 1.0);
    if (string.empty() || end != string.c_str() + string.size() || ! std::isfinite (frequency)) return fallback;
    const float hz = static_cast<float> (std::clamp (frequency, 20.0, static_cast<double> (noise::maximumColorHz)));
    const auto& knots = noiseDisplayKnots();
    if (hz <= knots.front()) return 20.0;
    if (hz >= noise::maximumColorHz) return noise::maximumColorHz;
    const auto hi = std::upper_bound (knots.begin(), knots.end(), hz);
    const auto lo = std::prev (hi);
    const float scalar = static_cast<float> (lo - knots.begin()) + (hz - *lo) / (*hi - *lo);
    const float position = scalar <= 64.0f ? scalar / 128.0f : .5f + (scalar - 64.0f) / 126.0f;
    return effectProportionToValue (Session::EffectKind::polySynth, instruments::poly::noiseColorHz, position);
}

// MIDI Monitor's keyboard: all 128 notes, held ones lit by their velocity.
class MonitorKeyboard final : public juce::Component
{
public:
    void show (const std::array<uint8_t, 128>& next) { if (next != velocities) { velocities = next; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        static constexpr bool black[] { false, true, false, true, false, false, true, false, true, false, true, false };
        const auto lit = [this] (int note, juce::Colour base)
        { return velocities[(size_t) note] > 0 ? base.interpolatedWith (themes::colour (0xffe49a58), .35f + .65f * velocities[(size_t) note] / 127.0f) : base; };
        int whites = 0; for (int n = 0; n < 128; ++n) whites += black[n % 12] ? 0 : 1;
        const auto width = getWidth() / (float) whites, height = (float) getHeight();
        float x = 0;
        for (int n = 0; n < 128; ++n)
            if (! black[n % 12])
            {
                g.setColour (lit (n, themes::colour (0xffd8d8d8))); g.fillRect (x, 0.0f, width - .5f, height);
                if (n % 12 == 0 && n / 12 == 5) { g.setColour (themes::colour (0xff8e8e8e)); g.fillRect (x + 1, height - 3, width - 2.5f, 2.0f); } // C3
                x += width;
            }
        x = 0;
        for (int n = 0; n < 128; ++n)
        {
            if (black[n % 12]) { g.setColour (lit (n, themes::colour (0xff1e1e1e))); g.fillRect (x - width * .32f, 0.0f, width * .64f, height * .6f); }
            else x += width;
        }
    }
private:
    std::array<uint8_t, 128> velocities {};
};
class NativeEffectEditor final : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    NativeEffectEditor (Session& s, juce::String id, bool compactLayout = false, std::function<void (int)> automation = {})
        : session (s), pluginId (std::move (id)), compact (compactLayout), showAutomation (std::move (automation))
    {
        const auto initial = settings();
        kind = initial ? initial->kind : Session::EffectKind::equalizer;
        setName (juce::String (effectName (kind)) + " editor");
        look.setColour (juce::Slider::thumbColourId, themes::colour (0xffe49a58));
        look.setColour (juce::Slider::trackColourId, themes::colour (0xffe49a58));
        look.setColour (juce::Slider::textBoxTextColourId, themes::colour (0xffe9e9e9));
        look.setColour (juce::Slider::textBoxOutlineColourId, themes::colour (0xff515151));
        look.setColour (juce::ComboBox::backgroundColourId, themes::colour (0xff3a3a3a));
        if (! compact) setLookAndFeel (&look); // Inline editors inherit the host theme.
        const auto specs = effectParameters (kind);
        for (size_t i = 0; i < specs.size(); ++i)
        {
            // MIDI Map Mode finds the control by its mapping target.
            sliders[i].getProperties().set ("midiMapTarget", "device:" + pluginId + ":" + juce::String ((int) i));
            choices[i].getProperties().set ("midiMapTarget", "device:" + pluginId + ":" + juce::String ((int) i));
            const auto& spec = specs[i]; labels[i].setText (spec.label, juce::dontSendNotification);
            labels[i].setColour (juce::Label::textColourId, themes::colour (0xffbbbbbb)); addAndMakeVisible (labels[i]);
            if (compact) { labels[i].setFont (juce::FontOptions (9.5f)); labels[i].setJustificationType (juce::Justification::centred); labels[i].setMinimumHorizontalScale (.75f); }
            if (spec.choices)
            {
                auto& control = choices[i]; control.setName (spec.key); control.setTitle (juce::String (effectName (kind)) + " " + spec.label); // Spoken by screen readers.
                control.addItemList (juce::StringArray::fromTokens (spec.choices, "|", ""), 1);
                control.onChange = [this, i] { edit (i, static_cast<float> (choices[i].getSelectedId()-1)); };
                if (showAutomation) control.addMouseListener (this, false);
                addAndMakeVisible (control);
            }
            else
            {
                auto& control = sliders[i]; control.setName (spec.key); control.setTitle (juce::String (effectName (kind)) + " " + spec.label);
                const bool isNoiseColor = kind == Session::EffectKind::polySynth && i == instruments::poly::noiseColorHz;
                control.setRange (spec.minimum, spec.maximum, spec.integer ? 1.0 : 0.0);
                const bool filter1 = kind == Session::EffectKind::polySynth
                                  && (i == instruments::poly::filter1CutoffHz || i == instruments::poly::filter1Q);
                const bool amp1 = kind == Session::EffectKind::polySynth && i >= instruments::poly::amp1Attack && i <= instruments::poly::amp1Release;
                if (isNoiseColor || filter1 || amp1 || (kind == Session::EffectKind::polySynth && i == instruments::poly::ampSustainSeconds))
                    control.setNormalisableRange ({ spec.minimum, spec.maximum,
                        [this, i] (double, double, double position) -> double { return effectProportionToValue (kind, static_cast<int> (i), static_cast<float> (position)); },
                        [this, i] (double, double, double hz) -> double { return effectValueToProportion (kind, static_cast<int> (i), static_cast<float> (hz)); } });
                else if (spec.midpoint > spec.minimum && spec.midpoint < spec.maximum && spec.midpoint != 0)
                    control.setSkewFactorFromMidPoint (spec.midpoint);
                control.setSliderStyle (kind == Session::EffectKind::equalizer && ! compact ? juce::Slider::LinearHorizontal : juce::Slider::RotaryHorizontalVerticalDrag);
                if (compact)
                {
                    control.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 13);
                    control.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
                    control.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
                }
                else control.setTextBoxStyle (juce::Slider::TextBoxBelow, false, effectParameters (kind).size() > 16 ? 86 : 100, 21);
                const auto unit = juce::String (spec.unit);
                const bool percent = effectShowsPercent (spec);
                if (showAutomation) control.addMouseListener (this, false);
                control.setTextValueSuffix (percent || isNoiseColor ? juce::String() : unit); control.setDoubleClickReturnValue (true, spec.initial);
                control.semitones = unit.trim() == "st";
                if (isNoiseColor)
                {
                    control.textFromValueFunction = noiseColorText;
                    control.valueFromTextFunction = [this, i] (const juce::String& text)
                    {
                        return noiseColorFromText (text, sliders[i].getValue());
                    };
                }
                else if (percent)
                {
                    control.textFromValueFunction = [] (double v) { return juce::String (v*100, 1) + "%"; };
                    control.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue()/100; };
                }
                else if (amp1 && unit.trim() == "s") control.setNumDecimalPlacesToDisplay (3);
                else control.setNumDecimalPlacesToDisplay (spec.integer || unit.contains ("Hz") || unit.contains ("deg") ? 0 : unit.contains ("dB") || unit.contains ("ms") ? 1 : 2);
                control.updateText(); // The text box predates the formatter; refresh unchanged initial values.
                control.onDragStart = [this] { session.beginEditGesture ("Adjust " + juce::String (effectName (kind))); dragging = true; };
                control.onDragEnd = [this] { finishGesture(); };
                control.onValueChange = [this, i] { edit (i, static_cast<float> (sliders[i].getValue())); };
                addAndMakeVisible (control);
            }
        }
        error.setColour (juce::Label::textColourId, themes::colour (0xfff4ab84)); addAndMakeVisible (error);
        if (kind == Session::EffectKind::tuner)
        {
            tunerNote.setName ("Tuner note"); tunerDetail.setName ("Tuner detail");
            tunerNote.setFont (juce::FontOptions (compact ? 30.0f : 44.0f, juce::Font::bold)); tunerDetail.setFont (juce::FontOptions (compact ? 12.0f : 15.0f));
            for (auto* label : { &tunerNote, &tunerDetail })
            { label->setJustificationType (juce::Justification::centred); label->setInterceptsMouseClicks (false, false); addAndMakeVisible (*label); }
        }
        if (kind == Session::EffectKind::midiMonitor)
        {
            monitorChord.setName ("MIDI Monitor chord"); monitorNotes.setName ("MIDI Monitor notes"); monitorFlow.setName ("MIDI Monitor flow");
            monitorFreeze.setName ("MIDI Monitor freeze"); monitorClear.setName ("MIDI Monitor clear"); monitorKeys.setName ("MIDI Monitor keys");
            monitorChord.setFont (juce::FontOptions (15.0f, juce::Font::bold)); monitorChord.setColour (juce::Label::textColourId, themes::colour (0xffe9e9e9));
            monitorNotes.setFont (juce::FontOptions (10.0f)); monitorNotes.setColour (juce::Label::textColourId, themes::colour (0xffbbbbbb));
            monitorNotes.setMinimumHorizontalScale (.7f);
            monitorFlow.setMultiLine (true); monitorFlow.setReadOnly (true); monitorFlow.setCaretVisible (false); monitorFlow.setScrollbarsShown (true);
            monitorFlow.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain));
            monitorFlow.setColour (juce::TextEditor::backgroundColourId, themes::colour (0xff242424)); monitorFlow.setColour (juce::TextEditor::textColourId, themes::colour (0xffd0d0d0));
            monitorFlow.setColour (juce::TextEditor::outlineColourId, themes::colour (0xff3a3a3a));
            monitorFreeze.setClickingTogglesState (true); monitorFreeze.setTooltip ("Hold the flow of messages");
            monitorFreeze.setColour (juce::TextButton::buttonOnColourId, themes::colour (0xffe49a58)); monitorFreeze.setColour (juce::TextButton::textColourOnId, themes::colour (0xff1e1e1e));
            monitorFreeze.onClick = [this] { synchronise(); };
            monitorClear.setTooltip ("Clear the flow of messages");
            monitorClear.onClick = [this] { if (const auto reading = session.midiMonitor (pluginId)) monitorCleared = reading->total; monitorFlow.clear(); synchronise(); };
            for (auto* c : std::initializer_list<juce::Component*> { &monitorKeys, &monitorChord, &monitorNotes, &monitorFlow, &monitorFreeze, &monitorClear }) addAndMakeVisible (*c);
        }
        if (kind == Session::EffectKind::spectrum)
        {
            spectrumPeak.setName ("Spectrum peak"); spectrumPeak.setFont (juce::FontOptions (10.0f));
            spectrumPeak.setColour (juce::Label::textColourId, themes::colour (0xffbbbbbb));
            spectrumPeak.setJustificationType (juce::Justification::topRight); spectrumPeak.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (spectrumPeak);
        }
        const auto rows = static_cast<int> ((gridSize() + columns() - 1) / static_cast<size_t> (columns()));
        session.addChangeListener (this);
        if (compact) { setSize (8 + compactColumns() * compactCellWidth + displayWidth(), compactHeight); error.setVisible (false); }
        else setSize (kind == Session::EffectKind::equalizer ? 1000 : dense() ? 48 + columns() * 120 : 660,
            kind == Session::EffectKind::equalizer ? 640 : std::max (400, 96 + rows * (dense() ? 112 : 145) + (kind == Session::EffectKind::spectrum ? 220 : 0)));
        synchronise(); startTimerHz (15);
    }
    ~NativeEffectEditor() override
    { stopTimer(); session.removeChangeListener (this); finishGesture(); setLookAndFeel (nullptr); }
    void paint (juce::Graphics& g) override
    {
        if (compact) g.fillAll (themes::colour (0xff303030));
        if (kind == Session::EffectKind::tuner) paintTuner (g);
        if (kind == Session::EffectKind::spectrum) paintSpectrum (g);
        if (kind == Session::EffectKind::midiMonitor && compact) paintMonitor (g);
        if (compact) return;
        g.fillAll (themes::colour (0xff2b2b2b));
        g.setColour (themes::colour (0xffe49a58)); g.fillRect (24, 22, 5, 18);
        g.setColour (themes::colour (0xffe9e9e9)); g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText (juce::String (effectName (kind)).toUpperCase(), 42, 12, getWidth()-66, 38, juce::Justification::centredLeft);
        if (kind == Session::EffectKind::equalizer)
        {
            const juce::Rectangle<float> plot (24, 62, 952, 132);
            g.setColour (themes::colour (0xff242424)); g.fillRect (plot);
            g.setColour (themes::colour (0xff515151));
            for (int db : { -24, -12, 0, 12, 24 }) { const auto y = plot.getCentreY()-db*plot.getHeight()/48; g.drawHorizontalLine ((int)y, plot.getX(), plot.getRight()); }
            for (double hz : { 20, 100, 1000, 10000, 20000 })
            { const auto x = plot.getX()+std::log10(hz/20)*plot.getWidth()/3; g.drawVerticalLine ((int)x, plot.getY(), plot.getBottom()); }
            if (auto value = settings())
            {
                juce::Path path;
                // Display is the exact settled transfer function at the selected output rate.
                auto* device = session.audioDeviceManager().getCurrentAudioDevice();
                const auto rate = device ? device->getCurrentSampleRate() : 48000.0;
                for (int x = 0; x <= 952; ++x)
                {
                    const auto frequency = 20*std::pow (1000.0, x/952.0);
                    const auto z = std::polar (1.0, -2*juce::MathConstants<double>::pi*frequency/rate);
                    std::complex<double> response { 1, 0 };
                    for (size_t band = 0; band < 8; ++band)
                    {
                        const auto& v = value->values;
                        const auto c = NativeEffectDSP::eqCoefficients ((int)v[4*band], v[4*band+1], v[4*band+2], v[4*band+3], rate);
                        response *= (c[0]+c[1]*z+c[2]*z*z)/(1.0+c[3]*z+c[4]*z*z);
                    }
                    response = (1.0-value->values[33]) + static_cast<double> (value->values[33])*std::pow (10.0,value->values[32]/20.0)*response;
                    const auto db = 20*std::log10 (std::max (1e-10, std::abs (response)));
                    const auto y = plot.getCentreY()-std::clamp (db,-24.0,24.0)*plot.getHeight()/48;
                    if (x == 0) path.startNewSubPath (plot.getX(), (float)y); else path.lineTo (plot.getX()+x,(float)y);
                }
                g.setColour (themes::colour (0xffe49a58)); g.strokePath (path, juce::PathStrokeType (1.8f));
            }
            g.setFont (juce::FontOptions (11.0f)); g.setColour (themes::colour (0xffbbbbbb));
            for (double hz : { 20, 100, 1000, 10000, 20000 })
            {
                const auto x = 24 + std::log10 (hz/20) * 952/3;
                const auto text = hz >= 1000 ? juce::String(hz/1000,0)+" kHz" : juce::String(hz,0)+" Hz";
                g.drawText (text, std::clamp ((int)x-30, 24, 916), 195, 60, 20, juce::Justification::centred);
            }
        }
    }
    void resized() override
    {
        const auto specs = effectParameters (kind);
        if (kind == Session::EffectKind::spectrum) spectrumPeak.setBounds (displayArea().reduced (6, 4).removeFromTop (14));
        if (kind == Session::EffectKind::midiMonitor)
        {
            auto area = displayArea().reduced (6, 4);
            auto top = area.removeFromTop (22);
            monitorClear.setBounds (top.removeFromRight (46).reduced (0, 1)); top.removeFromRight (4);
            monitorFreeze.setBounds (top.removeFromRight (54).reduced (0, 1));
            monitorChord.setBounds (top.removeFromLeft (96)); monitorNotes.setBounds (top);
            area.removeFromTop (3); monitorKeys.setBounds (area.removeFromTop (compact ? 30 : 44)); area.removeFromTop (4);
            monitorFlow.setBounds (area);
        }
        if (kind == Session::EffectKind::tuner)
        {
            auto display = displayArea();
            tunerNote.setBounds (display.removeFromTop (display.getHeight() * 2 / 5));
            tunerDetail.setBounds (display.removeFromBottom (display.getHeight() / 3));
        }
        if (compact)
        {
            // Column-major grid of three rows, the density of an inline device.
            for (size_t i = 0; i < specs.size(); ++i)
            {
                const auto cell = gridCell (i);
                auto area = juce::Rectangle<int> (4 + static_cast<int> (cell / 3) * compactCellWidth, 2 + static_cast<int> (cell % 3) * compactRowHeight, compactCellWidth - 2, compactRowHeight - 2);
                labels[i].setBounds (area.removeFromTop (13));
                if (specs[i].choices) choices[i].setBounds (area.withSizeKeepingCentre (area.getWidth(), 20));
                else sliders[i].setBounds (area);
            }
            return;
        }
        for (size_t i = 0; i < specs.size(); ++i)
        {
            const auto cell = gridCell (i);
            juce::Rectangle<int> area;
            if (kind == Session::EffectKind::equalizer && i < 32)
                area = { 24+static_cast<int>(i/4)*120, 224+static_cast<int>(i%4)*84, 112, 82 };
            else if (kind == Session::EffectKind::equalizer)
                area = { 24+static_cast<int>(i-32)*160, 560, 148, 62 };
            else if (dense())
                area = { 24 + static_cast<int> (cell % 8) * 120, 62 + static_cast<int> (cell / 8) * 112, 112, 106 };
            else area = { 24+static_cast<int>(i%4)*156, 66+static_cast<int>(i/4)*145, 144, 136 };
            labels[i].setBounds (area.removeFromTop (20));
            if (specs[i].choices) choices[i].setBounds (area.withHeight (28));
            else sliders[i].setBounds (area);
        }
        error.setBounds (kind == Session::EffectKind::equalizer ? 360 : 20, getHeight()-25,
            kind == Session::EffectKind::equalizer ? 610 : getWidth()-40, 22);
    }
    void synchronise()
    {
        const auto snapshot = session.snapshot();
        const auto where = racks::locate (snapshot, pluginId);
        std::optional<Session::EffectSettings> value;
        if (where.device != nullptr && where.device->isNativeEffect) value = where.device->effect;
        const bool enabled = value.has_value() && ! session.isExporting();
        const auto specs = effectParameters (kind);
        // A control a rack's macro drives shows the macro's value and cannot be edited directly.
        std::array<bool, maximumControls> mapped {};
        if (value)
        {
            if (where.rack != nullptr)
                for (size_t i = 0; i < specs.size(); ++i)
                    if (const auto driven = racks::macroValue (*where.rack, pluginId, (int) i))
                    {
                        mapped[i] = true; value->values[i] = *driven;
                        const auto tip = "Mapped to " + racks::macroName (*where.rack, racks::macroOf (*where.rack, pluginId, (int) i));
                        sliders[i].setTooltip (tip); choices[i].setTooltip (tip);
                    }
        }
        // A control's automation shows as the mixer's faders show theirs: red while it follows its lane,
        // grey while overridden.
        std::array<const Session::AutomationLane*, maximumControls> lanes {};
        if (where.device != nullptr)
            for (const auto& a : where.device->automation)
                if (juce::isPositiveAndBelow (a.parameter, (int) specs.size()) && ! a.lane.points.empty()) lanes[(size_t) a.parameter] = &a.lane;
        for (size_t i = 0; i < specs.size(); ++i)
        {
            sliders[i].setEnabled (enabled && ! mapped[i]); choices[i].setEnabled (enabled && ! mapped[i]);
            if (! mapped[i])
            {
                const auto tip = lanes[i] == nullptr ? juce::String()
                               : lanes[i]->enabled ? juce::String (specs[i].label) + " follows its automation. Moving it overrides the automation until Re-Enable Automation."
                                                   : juce::String (specs[i].label) + " automation is overridden. Re-Enable Automation (beside the transport) to follow it again.";
                sliders[i].setTooltip (tip); choices[i].setTooltip (tip);
            }
            for (const auto id : { juce::Slider::thumbColourId, juce::Slider::rotarySliderFillColourId })
            {
                if (lanes[i] == nullptr) sliders[i].removeColour (id);
                else sliders[i].setColour (id, themes::colour (lanes[i]->enabled ? 0xffed5249 : 0xff969696));
            }
            if (value) { sliders[i].setValue (value->values[i], juce::dontSendNotification); choices[i].setSelectedId ((int)value->values[i]+1, juce::dontSendNotification); }
        }
        if (value && kind == Session::EffectKind::polySynth)
        {
            using namespace instruments::poly;
            const bool analog = value->values[pulseModel] != 0;
            for (const auto i : { osc1SubLevel, osc2SubLevel })
            {
                const auto shape = value->values[i == osc1SubLevel ? osc1Shape : osc2Shape];
                const bool enabled = shape == 3 || (shape == 0 && value->values[sawModel] != 0) || (shape == 1 && analog);
                sliders[i].setEnabled (enabled); labels[i].setEnabled (enabled);
            }
            for (auto i : { osc1Width, osc2Width, osc1PulsePosition, osc2PulsePosition })
            {
                const bool visible = analog == (i == osc1PulsePosition || i == osc2PulsePosition);
                sliders[i].setVisible (visible);
                labels[i].setVisible (visible);
            }
        }
        if (value && kind == Session::EffectKind::equalizer)
            for (size_t band = 0; band < 8; ++band)
            {
                const auto type = value->values[4*band];
                sliders[4*band+1].setEnabled (enabled && type != 0);
                sliders[4*band+2].setEnabled (enabled && type >= 1 && type <= 3);
                sliders[4*band+3].setEnabled (enabled && type != 0);
            }
        if (value && kind == Session::EffectKind::delay)
        {
            sliders[0].setEnabled (enabled && value->values[8] == 0);
            sliders[1].setEnabled (enabled && value->values[7] == 0 && value->values[8] == 0);
            choices[9].setEnabled (enabled && value->values[8] != 0);
            choices[10].setEnabled (enabled && value->values[7] == 0 && value->values[8] != 0);
            sliders[2].setEnabled (enabled && value->values[6] == 0);
            sliders[5].setEnabled (enabled && value->values[6] == 0);
        }
        if (value && (kind == Session::EffectKind::autoFilter || kind == Session::EffectKind::autoPan))
        {
            const auto timing = static_cast<size_t> (effectParameterIndex (kind, kind == Session::EffectKind::autoPan ? "sync" : "lfoSync"));
            const bool synced = value->values[timing] != 0;
            sliders[timing - 1].setEnabled (enabled && ! synced); choices[timing + 1].setEnabled (enabled && synced);
        }
        if (value && kind == Session::EffectKind::tuner)
        {
            reading = session.tunerReading (pluginId);
            const bool hertz = value->values[1] != 0;
            tunerNote.setText (reading ? tuner::noteName (reading->note) : juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x94")), juce::dontSendNotification);
            tunerDetail.setText (! reading ? juce::String ("No pitch") : hertz ? juce::String (reading->frequency, 2) + " Hz"
                                 : (reading->cents >= 0 ? "+" : "") + juce::String (reading->cents, 1) + " ct", juce::dontSendNotification);
            tunerNote.setColour (juce::Label::textColourId, ! reading ? themes::colour (0xff8e8e8e) : inTune() ? themes::colour (0xff48d17e) : themes::colour (0xffed5249));
            tunerDetail.setColour (juce::Label::textColourId, themes::colour (0xffbbbbbb));
        }
        if (value && kind == Session::EffectKind::spectrum) updateSpectrum (*value);
        if (value && kind == Session::EffectKind::midiMonitor) updateMonitor();
        if (value)
        {
            const auto& v = value->values;
            if (kind == Session::EffectKind::polySynth)
            {
                namespace poly = instruments::poly;
                const bool ampOn = v[poly::ampPathMode] == static_cast<float> (poly::AmpPathMode::on);
                const bool nativeContour = ampOn && v[poly::ampContour] != 0;
                choices[poly::ampContour].setEnabled (enabled && ampOn && ! mapped[poly::ampContour]);
                for (auto i : { poly::amp1Attack, poly::amp1Decay, poly::amp1Sustain, poly::amp1Release })
                    sliders[i].setEnabled (enabled && nativeContour && ! mapped[i]);
                for (auto i : { poly::ampAttack, poly::ampDecay, poly::ampSustain, poly::ampRelease })
                    sliders[i].setEnabled (enabled && ! nativeContour && ! mapped[i]);
                const bool lowPass24 = v[poly::filterType] == 2;
                const bool filter1 = lowPass24 && v[poly::filter24Model] != 0;
                choices[poly::filter24Model].setEnabled (enabled && lowPass24 && ! mapped[poly::filter24Model]);
                sliders[poly::filter1CutoffHz].setEnabled (enabled && filter1 && ! mapped[poly::filter1CutoffHz]);
                sliders[poly::filter1Q].setEnabled (enabled && filter1 && ! mapped[poly::filter1Q]);
                sliders[poly::cutoff].setEnabled (enabled && ! filter1 && ! mapped[poly::cutoff]);
                sliders[poly::resonance].setEnabled (enabled && ! filter1 && ! mapped[poly::resonance]);
            }
            if (kind == Session::EffectKind::arpeggiator) sliders[6].setEnabled (enabled && v[5] != 0);
            if (kind == Session::EffectKind::velocity) { sliders[6].setEnabled (enabled && v[0] == 2); for (size_t i = 3; i <= 5; ++i) sliders[i].setEnabled (enabled && v[0] != 2); }
            if (kind == Session::EffectKind::noteLength) { sliders[2].setEnabled (enabled && v[1] == 0); choices[3].setEnabled (enabled && v[1] != 0); }
            if (kind == Session::EffectKind::noteEcho) { choices[2].setEnabled (enabled && v[1] != 0); sliders[3].setEnabled (enabled && v[1] != 0); sliders[4].setEnabled (enabled && v[1] == 0); }
        }
        repaint();
    }
    // Right-clicking a control offers its automation lane.
    void mouseDown (const juce::MouseEvent& event) override
    {
        if (! showAutomation || ! event.mods.isPopupMenu()) return;
        for (size_t i = 0; i < effectParameters (kind).size(); ++i)
            if (event.eventComponent == &sliders[i] || event.eventComponent == &choices[i])
            {
                juce::PopupMenu menu; menu.addItem (1, "Show Automation for " + juce::String (effectParameters (kind)[i].label));
                // Re-Enable Automation while a move has switched the control's lane off, as the reference's menu offers it.
                const auto laneKey = "device:" + pluginId + ":" + juce::String ((int) i);
                if (session.hasAutomation (laneKey)) menu.addItem (4, "Delete Automation");
                if (session.overriddenAutomation().contains (laneKey)) menu.addItem (3, "Re-Enable Automation");
                // Inside a rack, a control can be mapped to one of the rack's macros, or unmapped.
                juce::String rackId; int mappedTo = -1;
                {
                    const auto snapshot = session.snapshot();
                    if (const auto where = racks::locate (snapshot, pluginId); where.rack != nullptr)
                    {
                        rackId = where.rack->id; mappedTo = racks::macroOf (*where.rack, pluginId, (int) i);
                        juce::PopupMenu macros;
                        for (int m = 0; m < Session::rackMacroCount; ++m) macros.addItem (100 + m, racks::macroName (*where.rack, m), m != mappedTo);
                        menu.addSeparator(); menu.addSubMenu ("Map to Macro", macros);
                        if (mappedTo >= 0) menu.addItem (2, "Remove Mapping from " + racks::macroName (*where.rack, mappedTo));
                    }
                }
                auto safe = juce::Component::SafePointer<NativeEffectEditor> (this);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (event.eventComponent), [safe, i, rackId, mappedTo, laneKey] (int choice)
                {
                    if (safe == nullptr) return;
                    if (choice == 1) safe->requestAutomation ((int) i);
                    else if (choice == 3) { safe->finishGesture(); safe->session.reEnableAutomation (laneKey); }
                    else if (choice == 4) { safe->finishGesture(); safe->session.deleteAutomation (laneKey); }
                    else if (choice == 2) safe->mapToMacro ((int) i, rackId, -1, mappedTo);
                    else if (choice >= 100) safe->mapToMacro ((int) i, rackId, choice - 100, mappedTo);
                });
                return;
            }
    }
    void requestAutomation (int parameter) { finishGesture(); if (showAutomation) showAutomation (parameter); }
    // Maps a control to a macro over its whole range (macro -1 removes the mapping from `previous`).
    void mapToMacro (int parameter, const juce::String& rackId, int macro, int previous)
    {
        finishGesture();
        const auto& field = effectParameters (kind)[(size_t) parameter];
        const auto result = macro < 0 ? session.removeRackMacroMapping (rackId, previous, pluginId, parameter)
                                      : session.setRackMacroMapping (rackId, { macro, pluginId, parameter, field.minimum, field.maximum });
        error.setText (result.failed() ? result.getErrorMessage() : juce::String(), juce::dontSendNotification);
        synchronise();
    }
private:
    // The Tuner's Classic view in target mode: a circle on a -50 to +50 cent scale, green within
    // 3 cents of the note and red beyond, sharp to the right.
    static constexpr int tunerWidth = 220;
    static constexpr double inTuneCents = 3;
    bool inTune() const noexcept { return reading && std::abs (reading->cents) <= inTuneCents; }
    // Analysis devices draw beside their controls inline, or below them in a window.
    int displayWidth() const noexcept
    { return kind == Session::EffectKind::tuner ? tunerWidth : kind == Session::EffectKind::spectrum ? spectrumWidth : kind == Session::EffectKind::midiMonitor ? monitorWidth : 0; }
    juce::Rectangle<int> displayArea() const
    {
        if (compact) return { 8 + compactColumns() * compactCellWidth, 4, displayWidth() - 8, compactHeight - 8 };
        if (kind == Session::EffectKind::spectrum) return { 24, getHeight() - 236, getWidth() - 48, 206 };
        if (kind == Session::EffectKind::midiMonitor) return { 24, 62, getWidth() - 48, getHeight() - 100 };
        return { 24, 220, getWidth() - 48, getHeight() - 260 };
    }
    void paintTuner (juce::Graphics& g) const
    {
        const auto area = displayArea().toFloat();
        g.setColour (themes::colour (0xff242424)); g.fillRoundedRectangle (area, 4);
        const auto meter = area.withTrimmedTop (area.getHeight() * 2 / 5).withTrimmedBottom (area.getHeight() / 5).reduced (14, 4);
        const auto x = [&] (double cents) { return meter.getX() + (float) ((std::clamp (cents, -50.0, 50.0) + 50) / 100) * meter.getWidth(); };
        g.setColour (themes::colour (0xff515151));
        g.drawHorizontalLine ((int) meter.getCentreY(), meter.getX(), meter.getRight());
        for (int cents : { -50, -25, 0, 25, 50 }) g.drawVerticalLine ((int) x (cents), meter.getCentreY() - (cents == 0 ? 9.0f : 5.0f), meter.getCentreY() + (cents == 0 ? 9.0f : 5.0f));
        const auto radius = std::min (9.0f, meter.getHeight() / 2);
        g.setColour (themes::colour (0xff8e8e8e)); g.drawEllipse (x (0) - radius, meter.getCentreY() - radius, radius * 2, radius * 2, 1.5f);
        if (reading)
        {
            g.setColour (inTune() ? themes::colour (0xff48d17e) : themes::colour (0xffed5249));
            g.fillEllipse ((float) x (reading->cents) - radius + 2, meter.getCentreY() - radius + 2, radius * 2 - 4, radius * 2 - 4);
        }
    }
    // MIDI Monitor: the held keys, their chord and the flow of messages since Clear, which Freeze holds.
    static constexpr int monitorWidth = 420, monitorLines = 64;
    void updateMonitor()
    {
        const auto reading = session.midiMonitor (pluginId);
        if (! reading) return;
        std::array<uint8_t, 128> keys {}; juce::StringArray notes;
        for (const auto& n : reading->held)
        {
            keys[(size_t) n.pitch] = (uint8_t) std::max<int> (keys[(size_t) n.pitch], n.velocity);
            notes.add (midimonitor::noteName (n.pitch) + " " + juce::String (n.velocity));
        }
        monitorKeys.show (keys);
        monitorNotes.setText (notes.joinIntoString ("  "), juce::dontSendNotification);
        monitorChord.setText (reading->chord, juce::dontSendNotification);
        if (monitorFreeze.getToggleState()) return;
        const auto since = (size_t) std::min<uint64_t> (reading->messages.size(), reading->total - std::min (monitorCleared, reading->total));
        const auto shown = std::min<size_t> (since, monitorLines);
        juce::StringArray lines;
        for (auto i = reading->messages.size() - shown; i < reading->messages.size(); ++i)
            lines.add (juce::String (reading->messages[i].seconds, 3).paddedLeft (' ', 9) + "  " + midimonitor::describe (reading->messages[i]));
        if (const auto text = lines.joinIntoString ("\n"); text != monitorFlow.getText()) { monitorFlow.setText (text, false); monitorFlow.moveCaretToEnd(); }
    }
    void paintMonitor (juce::Graphics& g) const
    { g.setColour (themes::colour (0xff242424)); g.fillRoundedRectangle (displayArea().toFloat(), 4); }
    // Spectrum: the latest blocks averaged in power, the accumulated maximum, and the axis scales.
    static constexpr int spectrumWidth = 340;
    std::deque<std::vector<float>> spectrumHistory;
    std::vector<float> spectrumAverage, spectrumMaximum;
    double spectrumBinHz = 0;
    bool wasPlaying = false;
    int refreshMs = 0;
    void updateSpectrum (const Session::EffectSettings& value)
    {
        const auto& v = value.values;
        if (const int ms = (int) v[2]; ms != refreshMs) { refreshMs = ms; startTimer (ms); }
        // The maximum holds until playback restarts.
        const bool playing = session.snapshot().playing;
        if (playing && ! wasPlaying) spectrumMaximum.clear();
        wasPlaying = playing;
        if (const auto reading = session.spectrum (pluginId))
        {
            if (reading->decibels.size() != spectrumAverage.size()) { spectrumHistory.clear(); spectrumMaximum.clear(); }
            spectrumBinHz = reading->binHz;
            spectrumHistory.push_back (reading->decibels);
            while ((int) spectrumHistory.size() > (int) v[3]) spectrumHistory.pop_front();
            spectrumAverage.assign (reading->decibels.size(), 0.0f);
            for (size_t k = 0; k < spectrumAverage.size(); ++k)
            {
                double power = 0;
                for (const auto& block : spectrumHistory) power += std::pow (10.0, block[k] / 10.0);
                spectrumAverage[k] = (float) (10 * std::log10 (std::max (1e-20, power / (double) spectrumHistory.size())));
            }
            if (spectrumMaximum.size() != spectrumAverage.size()) spectrumMaximum = spectrumAverage;
            for (size_t k = 0; k < spectrumAverage.size(); ++k) spectrumMaximum[k] = std::max (spectrumMaximum[k], spectrumAverage[k]);
            size_t loudest = 1;
            for (size_t k = 1; k < spectrumAverage.size(); ++k) if (spectrumAverage[k] > spectrumAverage[loudest]) loudest = k;
            spectrumPeak.setText (juce::String (juce::roundToInt (loudest * spectrumBinHz)) + " Hz  " + juce::String (spectrumAverage[loudest], 1) + " dB", juce::dontSendNotification);
        }
        else spectrumPeak.setText ({}, juce::dontSendNotification);
    }
    void mouseUp (const juce::MouseEvent& event) override
    {
        // Clicking the display resets the maximum.
        if (kind == Session::EffectKind::spectrum && displayArea().contains (event.getEventRelativeTo (this).getPosition())) { spectrumMaximum = spectrumAverage; repaint(); }
    }
    void paintSpectrum (juce::Graphics& g) const
    {
        const auto area = displayArea().toFloat();
        g.setColour (themes::colour (0xff242424)); g.fillRoundedRectangle (area, 4);
        const auto value = settings(); if (! value) return;
        const auto& v = value->values;
        const auto plot = area.reduced (6, 18);
        const double nyquist = spectrumBinHz * std::max<size_t> (1, spectrumAverage.size() - 1);
        const int scale = (int) v[6];
        const auto xOf = [&] (double hz)
        {
            if (nyquist <= 0) return plot.getX();
            const double t = scale == 0 ? hz / nyquist : std::log10 (std::max (hz, 20.0) / 20) / std::log10 (std::max (nyquist, 40.0) / 20);
            return plot.getX() + (float) std::clamp (t, 0.0, 1.0) * plot.getWidth();
        };
        double top = v[9], bottom = v[8];
        if (v[7] != 0 && ! spectrumAverage.empty())
        {
            // Auto: the axis follows the loudest bin, 96 dB deep.
            const auto loudest = *std::max_element (spectrumAverage.begin() + 1, spectrumAverage.end());
            top = std::ceil (loudest / 6) * 6 + 6; bottom = top - 96;
        }
        if (top <= bottom) top = bottom + 1;
        const auto yOf = [&] (double db) { return plot.getBottom() - (float) std::clamp ((db - bottom) / (top - bottom), 0.0, 1.0) * plot.getHeight(); };
        g.setColour (themes::colour (0xff3a3a3a)); g.setFont (juce::FontOptions (9.0f));
        for (const double hz : { 100.0, 1000.0, 10000.0 })
            if (hz < nyquist)
            {
                g.drawVerticalLine ((int) xOf (hz), plot.getY(), plot.getBottom());
                g.setColour (themes::colour (0xff8e8e8e));
                g.drawText (scale == 2 ? tuner::noteName ((int) std::lround (12 * std::log2 (hz / 440) + 69)) : hz >= 1000 ? juce::String (hz / 1000, 0) + "k" : juce::String (hz, 0),
                            (int) xOf (hz) - 20, (int) plot.getBottom() + 2, 40, 12, juce::Justification::centred);
                g.setColour (themes::colour (0xff3a3a3a));
            }
        for (double db = std::ceil (bottom / 24) * 24; db <= top; db += 24) g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
        if (spectrumAverage.size() < 3) return;
        const auto curve = [&] (const std::vector<float>& bins, juce::Colour colour, bool fill)
        {
            g.setColour (colour);
            if (v[4] != 0 || fill)
            {
                // Bins: each pixel column shows the loudest bin falling in it.
                std::vector<float> column ((size_t) std::max (1, (int) plot.getWidth()), (float) bottom);
                for (size_t k = 1; k < bins.size(); ++k)
                {
                    const auto x = (int) (xOf (k * spectrumBinHz) - plot.getX());
                    if (x >= 0 && x < (int) column.size()) column[(size_t) x] = std::max (column[(size_t) x], bins[k]);
                }
                for (size_t x = 0; x < column.size(); ++x)
                    if (column[x] > bottom) g.fillRect (plot.getX() + x, yOf (column[x]), 1.0f, plot.getBottom() - yOf (column[x]));
                return;
            }
            juce::Path path;
            for (size_t k = 1; k < bins.size(); ++k)
            {
                const auto point = juce::Point<float> (xOf (k * spectrumBinHz), yOf (bins[k]));
                if (k == 1) path.startNewSubPath (point); else path.lineTo (point);
            }
            g.strokePath (path, juce::PathStrokeType (1.2f));
        };
        if (v[5] != 0 && spectrumMaximum.size() == spectrumAverage.size()) curve (spectrumMaximum, themes::colour (0xff6b6b6b), false);
        curve (spectrumAverage, themes::colour (0xffe49a58), false);
    }
    // Instruments and other large devices use a compact eight-column grid.
    bool dense() const noexcept { return effectParameters (kind).size() > 16; }
    static constexpr int compactCellWidth = 60, compactRowHeight = 62, compactHeight = 3 * compactRowHeight + 4;
    size_t gridSize() const noexcept { return effectParameters (kind).size() - (kind == Session::EffectKind::polySynth ? 2u : 0u); }
    size_t gridCell (size_t i) const noexcept
    {
        if (kind != Session::EffectKind::polySynth) return i;
        using namespace instruments::poly;
        if (i == osc1PulsePosition) return osc1Width;
        if (i == osc2PulsePosition) return osc2Width;
        return i > osc2PulsePosition ? i - 2 : i;
    }
    int compactColumns() const noexcept { return static_cast<int> ((gridSize() + 2) / 3); }
    int columns() const noexcept { return dense() ? 8 : 4; }
    std::optional<Session::EffectSettings> settings() const
    {
        const auto snapshot = session.snapshot();
        if (const auto where = racks::locate (snapshot, pluginId); where.device != nullptr && where.device->isNativeEffect) return where.device->effect;
        return {};
    }
    void edit (size_t index, float v)
    {
        if (auto value = settings())
        {
            value->values[index] = v; const auto result = session.setNativeEffectSettings (pluginId, *value);
            error.setText (result.failed() ? result.getErrorMessage() : juce::String(), juce::dontSendNotification);
        }
        synchronise();
    }
    void finishGesture() { if (dragging) { dragging = false; session.endEditGesture(); } }
    void changeListenerCallback (juce::ChangeBroadcaster*) override { synchronise(); }
    void timerCallback() override { synchronise(); }
    Session& session;
    juce::String pluginId;
    bool compact = false;
    std::function<void (int)> showAutomation;
    Session::EffectKind kind;
    juce::LookAndFeel_V4 look;
    static constexpr size_t maximumControls = std::tuple_size_v<decltype (Session::EffectSettings::values)>;
    std::array<ValueSlider, maximumControls> sliders;
    std::array<juce::ComboBox, maximumControls> choices;
    std::array<juce::Label, maximumControls> labels;
    juce::Label error, tunerNote, tunerDetail, spectrumPeak, monitorChord, monitorNotes;
    MonitorKeyboard monitorKeys;
    juce::TextEditor monitorFlow;
    juce::TextButton monitorFreeze { "Freeze" }, monitorClear { "Clear" };
    uint64_t monitorCleared = 0;
    std::optional<Session::TunerReading> reading;
    bool dragging = false;
};
}
std::unique_ptr<juce::Component> makeNativeEffectEditor (Session& session, const juce::String& id, bool compact, std::function<void (int)> showAutomation)
{ return std::make_unique<NativeEffectEditor> (session, id, compact, std::move (showAutomation)); }
#if HALFTRACK_TESTS_ENABLED
int runNativeEffectEditorTests (const juce::File& root)
{
    auto check = [] (bool v, const char* text) { if (! v) throw std::runtime_error (text); std::cout << "PASS effect editor: " << text << std::endl; };
    Session s (false); check (s.addMidiTrack().wasOk(), "create editor track");
    const int track = (int) s.snapshot().tracks.size() - 1; // New projects begin with two audio tracks.
    for (int type = 0; type < Session::deviceKindCount; ++type)
    {
        const auto kind = static_cast<Session::EffectKind> (type);
        if (Session::isRackKind (kind)) continue;
        const bool instrument = effectIsInstrument (kind);
        const auto before = s.snapshot().tracks[(size_t) track].plugins;
        if (instrument) check (s.setTrackInstrument (s.snapshot().tracks[(size_t) track].id, kind).wasOk(), "choose editor instrument");
        else check (s.addNativeEffect (track, kind).wasOk(), "add editor device");
        const auto devices = s.snapshot().tracks[(size_t) track].plugins; int position = 0;
        while (position < (int) before.size() && devices[(size_t) position].id == before[(size_t) position].id) ++position;
        const auto info = instrument ? s.snapshot().tracks[(size_t) track].instrument : devices[(size_t) position];
        check (info.isNativeEffect && info.effect.kind == kind, "device appears in its chain position");
        int requested = -1;
        auto editor = makeNativeEffectEditor (s, info.id, false, [&requested] (int parameter) { requested = parameter; });
        dynamic_cast<NativeEffectEditor&> (*editor).requestAutomation ((int) effectParameters (kind).size() - 1);
        check (requested == (int) effectParameters (kind).size() - 1, "a control's automation request reaches the host with its index");
        juce::Slider* slider = nullptr;
        const auto specs = effectParameters (kind); size_t index = 0;
        // The MIDI Monitor has no controls.
        if (! specs.empty())
        {
            while (index < specs.size() && specs[index].choices) ++index;
            for (auto* child : editor->getChildren()) if (auto* c = dynamic_cast<juce::Slider*> (child); c && c->getName() == specs[index].key) slider = c;
            check (slider != nullptr, "production control exists");
            slider->onDragStart(); slider->setValue (specs[index].minimum, juce::sendNotificationSync); slider->setValue (specs[index].maximum, juce::sendNotificationSync); slider->onDragEnd();
            const auto device = [&]
            {
                const auto snapshot = s.snapshot(); // Keep the temporary alive across the loop.
                if (snapshot.tracks[(size_t) track].instrument.id == info.id) return snapshot.tracks[(size_t) track].instrument;
                for (const auto& p : snapshot.tracks[(size_t) track].plugins) if (p.id == info.id) return p;
                return Session::PluginInfo {};
            };
            check (device().effect.values[index] == specs[index].maximum, "control changes actual engine value");
            s.undo(); check (device().effect == info.effect, "one undo restores full gesture"); s.redo();
            if (kind == Session::EffectKind::channelEq)
            {
                // A control's automation shows on it, as the faders' does: red following, grey overridden.
                auto& view = dynamic_cast<NativeEffectEditor&> (*editor);
                const auto normal = slider->findColour (juce::Slider::thumbColourId);
                const Session::AutomationLane lane { true, { { 0, specs[index].minimum }, { 4, specs[index].maximum } } };
                check (s.setDeviceAutomation (info.id, (int) index, lane).wasOk(), "automate the control"); view.synchronise();
                check (slider->findColour (juce::Slider::thumbColourId) == themes::colour (0xffed5249) && slider->getTooltip().contains ("follows its automation"), "it shows red, following its lane");
                auto off = lane; off.enabled = false;
                check (s.setDeviceAutomation (info.id, (int) index, off).wasOk(), "override the lane"); view.synchronise();
                check (slider->findColour (juce::Slider::thumbColourId) == themes::colour (0xff969696) && slider->getTooltip().contains ("overridden"), "grey, overridden");
                check (s.setDeviceAutomation (info.id, (int) index, {}).wasOk(), "clear the lane"); view.synchronise();
                check (slider->findColour (juce::Slider::thumbColourId) == normal && slider->getTooltip().isEmpty(), "and its own look again without automation");
            }
        }
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds()); const auto file = root.getChildFile ("effect-editor-"+juce::String(type)+".png");
        juce::FileOutputStream output (file); juce::PNGImageFormat png; check (png.writeImageToStream (image, output), "write original editor snapshot");
        const auto open = [&] { return instrument ? s.showInstrumentEditor (track) : s.showPluginEditor (track, position); };
        check (open().wasOk(), "native editor window opens");
        check ((instrument ? s.setTrackInstrument (s.snapshot().tracks[(size_t) track].id, std::nullopt) : s.removePlugin (track, position)).wasOk(), "remove device with open window");
        static_cast<NativeEffectEditor*> (editor.get())->synchronise(); check (slider == nullptr || ! slider->isEnabled(), "removed device disables retained editor");
        s.undo(); check (open().wasOk(), "undo restores reopenable native editor"); s.closePluginEditors();
        if (instrument) check (s.setTrackInstrument (s.snapshot().tracks[(size_t) track].id, std::nullopt).wasOk(), "restore the built-in synth before the next instrument");
    }
    check (s.newProject().wasOk(), "replace project after editor lifecycle checks"); return 0;
}
#endif
}
