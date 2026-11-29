#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments::vco
{
inline float subLevel (float position) noexcept
{
    const float u = std::clamp (position, 0.0f, 1.0f);
    const float scalar = u <= 0.5f ? 128.0f * u : std::fma (126.0f, u, 1.0f);
    const float exponent = (scalar * (1.0f / 127.0f)) * std::log (100.0f);
    return std::fma (0.99f, (std::exp (exponent) - 1.0f) / 99.0f, 0.01f);
}

inline float sineWaveAtPhase (float phase) noexcept
{
    constexpr auto linear = std::bit_cast<float> (std::uint32_t { 0x40c30434 });
    constexpr auto quartic = std::bit_cast<float> (std::uint32_t { 0x42f3c541 });
    constexpr auto cubic = std::bit_cast<float> (std::uint32_t { 0xc2aaa3ae });
    constexpr auto quintic = std::bit_cast<float> (std::uint32_t { 0xc2430434 });
    const float p2 = phase * phase;
    const float first = linear * phase;
    const float higher = std::fma (std::fma (p2, quintic, cubic), phase, p2 * quartic);
    return std::fma (higher, p2, std::fma (first, phase, first));
}

// The sub sine advances at half speed only while its level exceeds the physical minimum.
struct SineSource
{
    float phase = 0.0f, subPhase = 0.0f;

    float next (float period, float subGain = 0.0f) noexcept
    {
        const float advanced = phase + 1.0f / period;
        phase = advanced - std::floor (advanced);

        const float main = sineWaveAtPhase (phase);
        if (subGain <= 0.01f)
        {
            subPhase = phase;
            return 0.7f * main;
        }
        const float advancedSub = subPhase + 0.5f / period;
        subPhase = advancedSub - std::floor (advancedSub);
        return 0.7f * std::fma (sineWaveAtPhase (subPhase), subGain, main);
    }
};
}
