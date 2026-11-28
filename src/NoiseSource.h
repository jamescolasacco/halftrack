#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::noise
{
constexpr float stockColorHz = 681.8681640625f;
constexpr float maximumColorHz = 22000.0f;

// The knob spans 0..64..127 across two equal halves of its travel. Its receiver
// evaluates the exponential in float before scaling it to Hz.
inline float colorFromPosition (float position) noexcept
{
    const float u = std::clamp (position, 0.0f, 1.0f);
    const float scalar = u <= .5f ? 128.0f * u : std::fma (126.0f, u, 1.0f);
    constexpr auto reciprocal127 = std::bit_cast<float> (std::uint32_t { 0x3c010204 });
    constexpr auto log1100 = std::bit_cast<float> (std::uint32_t { 0x40e0191d });
    const float exponential = std::exp ((scalar * reciprocal127) * log1100);
    return std::fma (21980.0f, (exponential - 1.0f) / 1099.0f, 20.0f);
}

inline float positionFromColor (float hz) noexcept
{
    if (hz <= 20.0f) return 0.0f;
    if (hz >= maximumColorHz) return 1.0f;
    if (hz == stockColorHz) return .5f;
    const double scalar = 127.0 * std::log (static_cast<double> (hz) / 20.0) / std::log (1100.0);
    return static_cast<float> (scalar <= 64.0 ? scalar / 128.0 : (scalar - 1.0) / 126.0);
}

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

class ColorRamp
{
public:
    void reset (double sampleRate, float colorHz) noexcept
    {
        current = target = colorHz;
        framesUntilUpdate = steps = 0;
        coefficients = Coefficients::from (sampleRate, current);
    }

    void setTarget (float colorHz) noexcept
    {
        if (target == colorHz) return;
        target = colorHz;
        steps = target == current ? 0 : 40;
        increment = (target - current) / 40.0f;
    }

    Coefficients advance (double sampleRate) noexcept
    {
        if (framesUntilUpdate == 0)
        {
            if (steps > 0)
            {
                current = --steps == 0 ? target : current + increment;
                coefficients = Coefficients::from (sampleRate, current);
            }
            framesUntilUpdate = 100;
        }
        else --framesUntilUpdate;
        return coefficients;
    }

    float currentHz() const noexcept { return current; }
    int countdown() const noexcept { return framesUntilUpdate; }
    int remainingSteps() const noexcept { return steps; }

private:
    Coefficients coefficients;
    float current = 22000.0f, target = 22000.0f, increment = 0.0f;
    int steps = 0, framesUntilUpdate = 0;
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
