#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments
{
// A finite amplifier envelope stage. Each frame exposes the current value
// before advancement, including the final sample before snapping to target.
class AmplifierSegment
{
public:
    void start (float level, float targetLevel, float seconds, float sampleRate, bool curved) noexcept
    {
        current = level;
        target = targetLevel;
        duration = seconds;
        exponential = curved;
        setRemainingTime (seconds, sampleRate);
    }

    void retime (float seconds, float sampleRate) noexcept
    {
        if (duration == seconds) return;
        const float remaining = static_cast<float> (framesRemaining) / sampleRate + (seconds - duration);
        duration = seconds;
        setRemainingTime (remaining, sampleRate);
    }

    void retarget (float targetLevel, float sampleRate) noexcept
    {
        if (target == targetLevel) return;
        target = targetLevel;
        setRemainingTime (static_cast<float> (framesRemaining) / sampleRate, sampleRate);
    }

    float next() noexcept
    {
        const float result = current;
        if (framesRemaining > 0)
        {
            current = exponential ? std::fma (asymptote, rateCoefficient, -(current * feedback)) : current + increment;
            --framesRemaining;
        }
        else current = target;
        return result;
    }

    float value() const noexcept { return current; }
    int remainingFrames() const noexcept { return framesRemaining; }
    bool curved() const noexcept { return exponential; }

private:
    void setRemainingTime (float seconds, float sampleRate) noexcept
    {
        const float frames = seconds * sampleRate;
        framesRemaining = frames > 0.0f ? static_cast<int> (frames) : 0;
        if (framesRemaining == 0) { current = target; return; }
        if (! exponential)
        {
            increment = (target - current) / static_cast<float> (framesRemaining);
            return;
        }

        constexpr auto curveRate = std::bit_cast<float> (std::uint32_t { 0x405f66f4 });
        constexpr auto overshoot = std::bit_cast<float> (std::uint32_t { 0x3f8404b4 });
        rateCoefficient = curveRate / frames;
        feedback = rateCoefficient - 1.0f;
        asymptote = std::fma (target - current, overshoot, current);
    }

    float current = 0, target = 0, duration = 0, asymptote = 0, rateCoefficient = 0, feedback = 0, increment = 0;
    int framesRemaining = 0;
    bool exponential = true;
};

// Older Poly Synth projects expose only the finite sustain segment.
class SustainSegment : public AmplifierSegment
{
public:
    void start (float level, float seconds, float sampleRate) noexcept
    {
        AmplifierSegment::start (level, 0.0f, seconds, sampleRate, true);
    }
};
}
