#pragma once

#include "VoiceAmplifier.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace halftrack::testdata
{
inline bool hostedOutputMatchesCapture()
{
    // Signed neighbours of the silence gate and saturation knee, ordinary
    // audio, extreme finite inputs, infinities and a quiet NaN.
    constexpr std::array<std::uint32_t, 21> boundaries {
        0u, 1u, 0x00800000u, 0x3189705eu, 0x3189705fu, 0x31897060u,
        0x3e800000u, 0x3f800000u, 0x40333331u, 0x40333332u, 0x40333333u,
        0x40333334u, 0x40333335u, 0x40400000u, 0x40800000u, 0x40c00000u,
        0x41800000u, 0x55000000u, 0x7f7fffffu, 0x7f800000u, 0x7fc01234u
    };
    std::vector<float> inputs;
    const auto addBothSigns = [&inputs] (std::uint32_t magnitude)
    {
        inputs.push_back (std::bit_cast<float> (magnitude));
        inputs.push_back (std::bit_cast<float> (magnitude | 0x80000000u));
    };
    for (const auto word : boundaries)
        addBothSigns (word);
    for (std::uint32_t i = 0; i < 907; ++i)
        addBothSigns (0x40200000u + ((i * 2654435761u) % 0x02000000u));

    std::uint64_t digest = 0xcbf29ce484222325ull;
    const auto append = [&digest] (float value)
    {
        const auto word = std::bit_cast<std::uint32_t> (value);
        for (unsigned shift = 0; shift < 32; shift += 8)
            digest = (digest ^ ((word >> shift) & 0xffu)) * 0x100000001b3ull;
    };

    constexpr std::array<std::size_t, 11> blockSizes { 1, 2, 3, 4, 5, 7, 8, 13, 64, 129, 257 };
    for (auto size : blockSizes)
    {
        for (std::size_t offset = 0; offset < inputs.size(); offset += size)
        {
            const auto count = std::min (size, inputs.size() - offset);
            const auto firstTailFrame = count - count % 4;
            for (std::size_t i = 0; i < count; ++i)
            {
                const bool tail = i >= firstTailFrame;
                append (instruments::amplifier::hostOutputSample (inputs[offset + i], tail));
                append (instruments::amplifier::hostOutputSample (inputs[offset + count - 1 - i], tail));
            }
        }
    }
    // Independent measurements of 20,416 stereo frames through the original
    // quarter-gain stage, stereo output routine and fourfold gain restoration.
    return digest == 0x9938ee76b3c65856ull;
}
}
