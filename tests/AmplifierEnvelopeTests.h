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
}
