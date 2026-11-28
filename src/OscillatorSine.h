#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments::vco
{
// A running source latches its pitch input once every 41 frames. The 40
// intervening frames interpolate the period in samples, not the frequency.
struct SinePitchClock
{
    void reset (float basePeriod) noexcept
    {
        current = target = basePeriod;
        remaining = 0;
    }

    float advance (float wantedPeriod) noexcept
    {
        if (remaining > 0)
            current = --remaining == 0 ? target : current + step;
        if (countdown == 0)
        {
            countdown = 40;
            target = wantedPeriod;
            remaining = current == target ? 0 : 40;
            step = (target - current) / 40.0f;
        }
        else --countdown;
        return current;
    }

private:
    float current = 1.0f, target = 1.0f, step = 0.0f;
    int remaining = 0, countdown = 0;
};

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
