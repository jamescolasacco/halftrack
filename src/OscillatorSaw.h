#pragma once

#include <array>
#include <cmath>
#include <numbers>

namespace halftrack::instruments::vco
{
// An oscillator edge starts one fractional-delay, Hann-windowed sinc impulse.
// Build the shared table at prepare time, outside the render callback.
using SawImpulseTable = std::array<float, 26 * 32 + 1>;
inline const SawImpulseTable& sawImpulseTable()
{
    static const SawImpulseTable table = [] {
        SawImpulseTable result {};
        for (size_t i = 0; i < result.size(); ++i)
        {
            const double x = static_cast<double> (i) / 32.0 - 13.0;
            const double angle = x * std::numbers::pi;
            const double window = std::fma (0.5, std::cos (x * (2.0 * std::numbers::pi / 27.0)), 0.5);
            result[i] = x == 0 ? 1.0f : static_cast<float> ((window * std::sin (angle)) / angle);
        }
        return result;
    }();
    return table;
}

class OscillatorEdges
{
public:
    // The half-frequency square changes polarity once per oscillator cycle. Updates apply
    // to the impulses still sounding, including the edge that started before a level edit.
    void setSubLevel (float physical, bool pulse) noexcept
    {
        const float gain = physical > 0.01f ? physical : 0.0f;
        if (gain == subGain) return;
        subGain = gain;
        for (size_t i = 0; i < impulses.size(); ++i)
        {
            const bool fallingPulseEdge = pulse && (i & 1u) != 0;
            const float subEdge = (i & (pulse ? 2u : 1u)) == 0 ? 1.0f : -1.0f;
            impulses[i].sign = fallingPulseEdge ? -1.0f : std::fma (subEdge, gain, 1.0f);
        }
    }
    void add (float delay, float sign) noexcept
    {
        newest = (newest + 1u) % impulses.size();
        auto& impulse = impulses[newest];
        const float subframe = (delay >= 1.0f ? 0.99f : delay) * 32.0f;
        impulse.index = static_cast<int> (subframe);
        impulse.fraction = subframe - static_cast<float> (impulse.index);
        if (subGain == 0.0f) impulse.sign = sign;
        impulse.active = true;
    }

    float advance (float slope, const SawImpulseTable& table) noexcept
    {
        float excitation = impulses[newest].advance (table) + slope;
        auto older = (newest + impulses.size() - 1) % impulses.size();
        // Each visit advances a finite 27-sample impulse, including when
        // all sixteen slots are occupied at very short oscillator periods.
        while (impulses[older].active)
        {
            excitation += impulses[older].advance (table);
            older = (older + impulses.size() - 1) % impulses.size();
        }
        return excitation;
    }

private:
    struct Impulse
    {
        int index = 0;
        float fraction = 0.0f;
        float sign = 1.0f;
        bool active = false;

        float advance (const SawImpulseTable& table) noexcept
        {
            if (! active) return 0.0f;
            if (index >= static_cast<int> (table.size()) - 1) { active = false; return 0.0f; }
            const auto i = static_cast<size_t> (index);
            const float sample = std::fma (table[i + 1] - table[i], fraction, table[i]);
            index += 32;
            return sign * sample;
        }
    };

    std::array<Impulse, 16> impulses {};
    size_t newest = 0;
    float subGain = 0.0f;
};

// A free-running unsynchronised saw.
class SawSource
{
public:
    void select (float currentPeriod, OscillatorEdges& edges) noexcept
    {
        edges = {};
        position = 0.5f;
        slope = -1.0f / currentPeriod;
        integral = 0.0f;
    }

    float next (float period, OscillatorEdges& edges, const SawImpulseTable& table, float subGain = 0.0f) noexcept
    {
        edges.setSubLevel (subGain, false);
        if (slope == 0.0f) slope = -1.0f / period;
        const float edge = position / slope + 13.0f;
        if (edge >= 0.0f)
        {
            edges.add (edge, 1.0f);
            position += 1.0f;
        }
        slope = -1.0f / period;
        const float excitation = edges.advance (slope, table);
        position += slope;
        integral = std::fma (integral, 0.9995f, excitation);
        return -integral;
    }

private:
    float position = 0.5f, slope = 0.0f, integral = 0.0f;
};
}
