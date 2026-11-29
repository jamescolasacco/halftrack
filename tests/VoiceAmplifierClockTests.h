#pragma once

#include "NativeEffects.h"
#include "VoiceAmplifierClock.h"
#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace halftrack::tests
{
template <typename Check>
void amplifierClockSamples (Check check)
{
    using namespace instruments::amplifier;
    struct Step { int frames; float pan, level; bool enabled; };
    constexpr Step edits[] {
        { 523, .5f, .125f, true }, { 233, 1, .75f, true }, { 43, 1, .75f, false },
        { 193, .33f, 1.25f, false }, { 53, .33f, 1.25f, true }, { 441, .33f, 1.25f, true },
        { 4021, 0, .375f, true }, { 919, .5f, .125f, true }, { 3741, .5f, .125f, true }
    };
    struct Reference { int rate; const char* digest; };
    constexpr Reference captures[] {
        { 32000, "27a2477f1d9424bfce0152e3ea2fceb8bffe2855ca6d156a98f821d6b032ca7e" },
        { 44100, "a847cb141c6f7af1f71e1be1dcde786ecf561cda4b135474b7e7658e5457fc88" },
        { 48000, "679276db1d6689fca866a960ab448aeadae551520f78fed492f94ec0c1cc26aa" },
        { 96000, "ff6fbfaa53e57d5991cabc0112bce032598b06e548ae557c2040c1f85d3947fa" }
    };
    for (const auto& capture : captures)
    {
        ControlClock clock;
        clock.startSettled (capture.rate, .125f, .5f);
        std::vector<std::uint32_t> words;
        for (const auto& edit : edits)
            for (int i = 0; i < edit.frames; ++i)
            {
                const auto gains = edit.enabled ? clock.advance (edit.level, edit.pan) : Stereo {};
                words.push_back (std::bit_cast<std::uint32_t> (gains.left));
                words.push_back (std::bit_cast<std::uint32_t> (gains.right));
            }
        check (juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString() == capture.digest,
               "captured amplifier control motion at " + juce::String (capture.rate) + " Hz");
    }
}

template <typename Check>
void amplifierClockPlayback (Check check)
{
    using namespace instruments;
    struct Reading { int frame; double level, leftPan, rightPan; };
    constexpr Reading readings[] {
        { 0, 1.0, 1.0, 1.0 }, { 108, 1.05705345, .98017484, 1.01940608 },
        { 500, 1.26202500, .90557659, 1.08549213 }, { 2100, 2.09933472, .55560654, 1.29200768 },
        { 4359, 3.28213978, 0, 1.39130425 }
    };
    for (const bool changePan : { false, true })
    {
        constexpr auto kind = Session::EffectKind::polySynth;
        auto patch = defaultEffectSettings (kind);
        patch.values[poly::osc1Shape] = 3;
        patch.values[poly::osc2Enabled] = 0;
        patch.values[poly::filterType] = 0;
        patch.values[poly::ampAttack] = 0;
        patch.values[poly::ampSustain] = 1;
        patch.values[poly::velocityAmp] = 0;
        InstrumentDSP baseline, edited;
        for (auto* dsp : { &baseline, &edited })
        {
            dsp->prepare (48000, kind);
            dsp->configure (patch);
            dsp->noteOn (1, 69, 1.0f);
            dsp->render (nullptr, nullptr, 545);
        }
        patch.values[changePan ? poly::ampPathPan : poly::ampPathLevel] = changePan ? 1.0f : .7f;
        edited.configure (patch);
        juce::AudioBuffer<float> steady (2, 4360), moving (2, 4360);
        steady.clear();
        moving.clear();
        baseline.render (steady.getWritePointer (0), steady.getWritePointer (1), steady.getNumSamples());
        // MIDI splits and varying playback blocks must preserve the same sample clock.
        for (int start = 0; start < moving.getNumSamples(); start += 137)
            edited.render (moving.getWritePointer (0, start), moving.getWritePointer (1, start),
                           std::min (137, moving.getNumSamples() - start));
        bool matches = true;
        for (const auto& reading : readings)
            for (int channel = 0; channel < 2; ++channel)
            {
                const auto expected = changePan ? (channel == 0 ? reading.leftPan : reading.rightPan) : reading.level;
                const auto source = steady.getSample (channel, reading.frame);
                matches &= std::abs (moving.getSample (channel, reading.frame) - expected * source) < 0.000001;
            }
        check (matches, changePan ? "sustained note follows the measured amplifier pan transition"
                                  : "sustained note follows the measured amplifier level transition");
    }
}
}
