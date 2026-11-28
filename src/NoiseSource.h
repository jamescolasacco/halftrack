#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::noise
{
struct Coefficients
{
    float feedforward = 1.0f, feedback = 0.0f;

    static Coefficients from (double sampleRate, float colorHz) noexcept
    {
        constexpr auto twoPi = std::bit_cast<float> (std::uint32_t { 0x40c90fdb });
        const float a = std::min (1.0f, (twoPi * colorHz) / static_cast<float> (sampleRate));
        return { a, a - 1.0f };
    }
};

class Source
{
public:
    void reset() noexcept { history = 0.0f; }

    // raw31 is a nonnegative 31-bit generator output. The reference rounds the
    // feedback multiply before its fused multiply-add, which matters at low color settings.
    float next (std::uint32_t raw31, Coefficients c) noexcept
    {
        constexpr auto scale = std::bit_cast<float> (std::uint32_t { 0xb0666666 });
        constexpr auto bias = std::bit_cast<float> (std::uint32_t { 0x3f666666 });
        const float input = std::fma (static_cast<float> (raw31), scale, bias);
        const float feedback = c.feedback * history;
        history = std::fma (input, c.feedforward, -feedback);
        return history;
    }

private:
    float history = 0.0f;
};
}
