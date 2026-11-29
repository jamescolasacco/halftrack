#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace halftrack
{
namespace utilityFilters
{
// Bilinear frequency prewarp used by both filters. Only the polynomial
// multiply-adds fuse. The surrounding state updates depend on float rounding.
inline float prewarp (float angularFrequency, float rate) noexcept
{
    const float angle = 0.5f * std::min (angularFrequency / rate, 0x1.911e5ap+1f);
    const float square = angle * angle;
    const float numerator = angle * std::fma (square, -0x1.8b5d64p-4f, 0x1.ffffeep-1f);
    const float denominator = std::fma (square, std::fma (square, 0x1.471610p-7f, -0x1.b82f20p-2f), 1.0f);
    return numerator / denominator;
}

class DcBlocker
{
public:
    void prepare (float rate) noexcept
    {
        g = prewarp (0x1.f6a7a2p+4f, rate); // 2 pi times 5 Hz
        damping = 2.0f + g;
        scale = g / (1.0f + g * damping);
        reset();
    }

    void reset() noexcept { channels = {}; }

    float process (std::size_t channel, float input) noexcept
    {
        auto& state = channels[channel];
        const float delta = input - state.low;
        const float bandStep = scale * (delta - damping * state.band);
        const float lowStep = scale * (g * delta + state.band);
        const float band = state.band + bandStep;
        const float low = state.low + lowStep;
        state.band += bandStep + bandStep;
        state.low += lowStep + lowStep;
        return (input - (band + band)) - low;
    }

private:
    struct State { float band = 0, low = 0; };
    std::array<State, 2> channels {};
    float g = 0, damping = 2, scale = 0;
};

class BassCrossover
{
public:
    void configure (float cutoff, float rate) noexcept
    {
        g = prewarp (0x1.921fb6p+2f * cutoff, rate);
        const float twiceG = g + g;
        poleScale = twiceG / (twiceG + 2.0f);
        damping = 1.0f + g;
        scale = g / std::fma (g, damping, 1.0f);
    }

    void reset() noexcept { mid = {}; side = {}; }

    float highSide (float input) noexcept { return process (side, input, true); }

    struct LowBands { float mid, side; };

    LowBands audition (float midInput, float sideInput) noexcept
    {
        return { process (mid, midInput, false), process (side, sideInput, false) };
    }

private:
    struct State { float pole = 0, band = 0, low = 0; };

    float process (State& state, float input, bool highPass) noexcept
    {
        const float poleStep = poleScale * (input - state.pole);
        const float firstLow = state.pole + poleStep;
        state.pole = std::fma (2.0f, poleStep, state.pole);
        const float first = highPass ? input - firstLow : firstLow;
        const float delta = first - state.low;
        const float bandStep = scale * std::fma (-damping, state.band, delta);
        const float lowStep = scale * std::fma (g, delta, state.band);
        const float band = state.band + bandStep;
        const float low = state.low + lowStep;
        state.band = std::fma (2.0f, bandStep, state.band);
        state.low = std::fma (2.0f, lowStep, state.low);
        return highPass ? (first - band) - low : low;
    }

    State mid, side;
    float g = 0, damping = 1, scale = 0, poleScale = 0;
};
}
}
