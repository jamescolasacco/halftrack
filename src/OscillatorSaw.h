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

// A free-running saw with the sub oscillator and sync disabled.
class SawSource
{
public:
    void select (float currentPeriod) noexcept
    {
        impulses = {};
        newest = 0;
        position = 0.5f;
        slope = -1.0f / currentPeriod;
        integral = 0.0f;
    }

    float next (float period, const SawImpulseTable& table) noexcept
    {
        if (slope == 0.0f) slope = -1.0f / period;
        const float edge = position / slope + 13.0f;
        if (edge >= 0.0f)
        {
            newest = (newest + 1u) % impulses.size();
            auto& impulse = impulses[newest];
            const float subframe = (edge >= 1.0f ? 0.99f : edge) * 32.0f;
            impulse.index = static_cast<int> (subframe);
            impulse.fraction = subframe - static_cast<float> (impulse.index);
            impulse.active = true;
            position += 1.0f;
        }
        slope = -1.0f / period;
        float excitation = impulses[newest].advance (table) + slope;
        auto older = (newest + impulses.size() - 1) % impulses.size();
        // A traversal ages every visited impulse by one kernel sample. Even
        // above Nyquist each of the sixteen entries expires after 27 visits.
        while (impulses[older].active)
        {
            excitation += impulses[older].advance (table);
            older = (older + impulses.size() - 1) % impulses.size();
        }
        position += slope;
        integral = std::fma (integral, 0.9995f, excitation);
        return -integral;
    }

private:
    struct Impulse
    {
        int index = 0;
        float fraction = 0.0f;
        bool active = false;

        float advance (const SawImpulseTable& table) noexcept
        {
            if (! active) return 0.0f;
            if (index >= static_cast<int> (table.size()) - 1) { active = false; return 0.0f; }
            const auto i = static_cast<size_t> (index);
            const float sample = std::fma (table[i + 1] - table[i], fraction, table[i]);
            index += 32;
            return sample;
        }
    };

    std::array<Impulse, 16> impulses {};
    size_t newest = 0;
    float position = 0.5f, slope = 0.0f, integral = 0.0f;
};
}
