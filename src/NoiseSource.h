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
