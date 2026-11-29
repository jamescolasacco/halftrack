#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments
{
// Finite, exponential sustain segment of the first polyphonic amplifier.
// The current sample is emitted before the envelope advances. Keeping the
// separate float multiply here matters even for the 1000-second setting.
class SustainSegment
{
public:
    void start (float level, float seconds, float sampleRate) noexcept
    {
        current = level;
        duration = seconds;
        setRemainingTime (seconds, sampleRate);
    }

    void retime (float seconds, float sampleRate) noexcept
    {
        if (duration == seconds) return;
        const float remaining = static_cast<float> (framesRemaining) / sampleRate + (seconds - duration);
        duration = seconds;
        setRemainingTime (remaining, sampleRate);
    }

    float next() noexcept
    {
        const float result = current;
        if (framesRemaining > 0)
        {
            current = std::fma (asymptote, rateCoefficient, -(current * feedback));
            --framesRemaining;
        }
        else current = 0.0f;
        return result;
    }

    float value() const noexcept { return current; }
    int remainingFrames() const noexcept { return framesRemaining; }

private:
    void setRemainingTime (float seconds, float sampleRate) noexcept
    {
        const float frames = seconds * sampleRate;
        framesRemaining = frames > 0.0f ? static_cast<int> (frames) : 0;
        if (framesRemaining == 0)
        {
            current = 0.0f;
            return;
        }
        constexpr auto curveRate = std::bit_cast<float> (std::uint32_t { 0x405f66f4 });
        constexpr auto overshoot = std::bit_cast<float> (std::uint32_t { 0x3f8404b4 });
        rateCoefficient = curveRate / frames;
        feedback = rateCoefficient - 1.0f;
        asymptote = std::fma (-current, overshoot, current);
    }

    float current = 0, duration = 0, asymptote = 0, rateCoefficient = 0, feedback = 0;
    int framesRemaining = 0;
};
}
