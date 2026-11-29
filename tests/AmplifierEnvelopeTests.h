#pragma once

#include "VoiceEnvelope.h"
#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace halftrack::testdata
{
inline bool amplifierEnvelopesMatchCapture()
{
    using namespace instruments::amplifier;
    const std::array<EnvelopeSettings, 3> profiles {{
        { .005f, .005f, 1.f, 1000.f, .005f },
        { .0073f, .013f, .395f, .1f, .019f },
        { .019f, .005f, .82f, 2.f, .008f }
    }};
    std::vector<std::uint32_t> words;
    for (const int rate : { 8000, 32000, 44100, 48000, 96000 })
        for (const auto& profile : profiles)
            for (const bool exponential : { false, true })
            {
                VoiceEnvelope envelope;
                auto settings = profile;
                settings.exponential = exponential;
                envelope.configure (settings, static_cast<float> (rate));
                const auto render = [&] (int frames)
                {
                    for (int i = 0; i < frames; ++i)
                        words.push_back (std::bit_cast<std::uint32_t> (envelope.next()));
                };
                const auto seconds = [&] (double time) { render (static_cast<int> (rate * time)); };
                render (9);
                envelope.trigger(); render (1); seconds (.001); seconds (.0034);
                envelope.trigger(); render (1); seconds (.003);
                envelope.release(); seconds (.0012);
                envelope.trigger(); render (1); seconds (.013); seconds (.017); seconds (.012);
                envelope.release(); seconds (.023); seconds (.017);
                envelope.trigger(); render (1); seconds (.020);
                envelope.release(); seconds (.012);
            }
    return words.size() == 168132 && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
        == "c0d7e8b742ba345c4bfabd7679542220b7980a758ebc507dd3b7171bbb5e9d40";
}

inline bool amplifierEnvelopeEditsMatchCapture()
{
    using namespace instruments::amplifier;
    std::vector<std::uint32_t> words;
    for (const int rate : { 8000, 32000, 44100, 48000, 96000 })
        for (const bool curved : { false, true })
        {
            VoiceEnvelope envelope;
            EnvelopeSettings settings { .0221f, .05f, .7f, .335f, .045f, curved, true };
            const auto apply = [&] { envelope.configure (settings, static_cast<float> (rate)); };
            const auto render = [&] (int count)
            {
                for (int i = 0; i < count; ++i)
                    words.push_back (std::bit_cast<std::uint32_t> (envelope.next()));
            };
            const auto seconds = [&] (double time) { render (static_cast<int> (rate * time)); };
            apply();
            envelope.trigger(); render (1); seconds (.003);
            settings.attack = .00732f; apply(); seconds (.008);
            settings.decay = .016f; apply(); seconds (.001);
            settings.sustain = .22f; apply(); seconds (.002);
            settings.exponential = ! curved; apply(); seconds (.019);
            settings.sustainTime = .175f; apply(); seconds (.025);
            settings.sustainTime = .105f; apply(); seconds (.025);
            envelope.release(); seconds (.004);
            settings.release = .0127f; apply(); seconds (.002);
            envelope.trigger(); render (1); seconds (.006);
            settings.sustain = .64f; apply(); seconds (.009);
            envelope.release(); seconds (.018);
        }
    return words.size() == 55656 && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
        == "046c5de9260402e6b6ac1f5949ee4499e79d47a7d32a2ffde28a59ae3169fde7";
}
}
