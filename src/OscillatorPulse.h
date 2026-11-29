#pragma once

#include "OscillatorSaw.h"
#include <algorithm>
#include <bit>
#include <cstdint>

namespace halftrack::instruments::vco
{
inline float pulseDuty (float position) noexcept
{
    const float scalar = position <= 0.5f ? 128.0f * position : std::fma (126.0f, position, 1.0f);
    constexpr auto scale = std::bit_cast<float> (std::uint32_t { 0x3b6f2eb7 });
    constexpr auto minimum = std::bit_cast<float> (std::uint32_t { 0x3d157d32 });
    return std::fma (scalar, scale, minimum);
}

// Unsynchronised pulse with fixed width or a change to its width control.
class PulseSource
{
public:
    void select (float period, float duty, OscillatorEdges& edges, float subGain = 0.0f) noexcept
    {
        edges = {};
        narrowHalf = false;
        edgeAge = 0.0f;
        integral = std::fma (0.5f, subGain, duty);
        width.reset (duty);
        narrowFrames.reset (period * duty);
    }

    void resetControls() noexcept
    {
        width.reset (width.target);
        narrowFrames.reset (narrowFrames.target);
    }

    void setDuty (float duty) noexcept
    {
        width.move (duty, 100);
    }

    float next (float period, float targetPeriod, bool controlDue, OscillatorEdges& edges, const SawImpulseTable& table, float subGain = 0.0f) noexcept
    {
        edges.setSubLevel (subGain, true);
        narrowFrames.advance();
        if (controlDue)
        {
            width.advance();
            const float desired = width.current * targetPeriod;
            const float limit = targetPeriod - 2.0f;
            narrowFrames.move (desired > limit ? limit : std::max (2.0f, desired), 40);
        }
        const float duration = narrowHalf ? narrowFrames.current : period - narrowFrames.current;
        const float edge = edgeAge - duration;
        if (edge >= 0.0f)
        {
            edgeAge = edge >= 1.0f ? 0.99f : edge;
            narrowHalf = ! narrowHalf;
            edges.add (edge, narrowHalf ? -1.0f : 1.0f);
        }
        edgeAge += 1.0f;
        integral = std::fma (integral, 0.999995f, edges.advance (0.0f, table));
        return -integral;
    }

private:
    struct Ramp
    {
        void reset (float value) noexcept { current = target = value; remaining = 0; }
        void move (float value, int steps) noexcept
        {
            target = value;
            remaining = current == target ? 0 : steps;
            step = (target - current) / static_cast<float> (steps);
        }
        void advance() noexcept
        {
            if (remaining > 0) current = --remaining == 0 ? target : current + step;
        }
        float current = 0.0f, target = 0.0f, step = 0.0f;
        int remaining = 0;
    };
    Ramp width, narrowFrames;
    bool narrowHalf = false;
    float edgeAge = 0.0f, integral = 0.0f;
};
}
