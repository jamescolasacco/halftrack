#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments::vco
{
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

// Free-running sine without hard sync or a sub-oscillator.
struct SineSource
{
    float phase = 0.0f;

    float next (float period) noexcept
    {
        const float advanced = phase + 1.0f / period;
        phase = advanced - std::floor (advanced);

        return 0.7f * sineWaveAtPhase (phase);
    }
};
}
