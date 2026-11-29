#pragma once

#include "OscillatorSine.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack::instruments::amplifier
{
struct Stereo
{
    float left, right;
};

namespace detail
{
inline float controlScalar (float position) noexcept
{
    const float u = std::fmax (0.0f, std::fmin (position, 1.0f));
    return u <= 0.5f ? 128.0f * u : std::fma (126.0f, u, 1.0f);
}

inline float exponentialLevel (float position, float logRatio, float ratio, float span) noexcept
{
    const float exponent = (controlScalar (position) * (1.0f / 127.0f)) * logRatio;
    const float fraction = (std::exp (exponent) - 1.0f) / (ratio - 1.0f);
    return std::fma (span, fraction, 0.01f);
}
}

// The source level and the amplifier level have the same lower bound but
// different upper bounds. The source gain is applied before the voice filter.
inline float oscillatorLevelFromNormalized (float position) noexcept
{
    constexpr auto log300 = std::bit_cast<float> (std::uint32_t { 0x40b68563 });
    return detail::exponentialLevel (position, log300, 300.0f, 2.99f);
}

inline float levelFromNormalized (float position) noexcept
{
    constexpr auto log200 = std::bit_cast<float> (std::uint32_t { 0x40a98bd1 });
    return detail::exponentialLevel (position, log200, 200.0f, 1.99f);
}

inline float sustainSecondsFromPosition (float position) noexcept
{
    constexpr auto logRange = std::bit_cast<float> (std::uint32_t { 0x41135d8e });
    const float scalar = detail::controlScalar (position) * (1.0f / 127.0f);
    const float fraction = (std::exp (scalar * logRange) - 1.0f) / 9999.0f;
    return std::min (1000.0f, std::fma (999.9f, fraction, 0.1f));
}

inline float positionFromSustainSeconds (float seconds) noexcept
{
    if (seconds <= 0.1f) return 0.0f;
    if (seconds >= 1000.0f) return 1.0f;
    const double scalar = 127.0 * std::log (static_cast<double> (seconds) * 10.0) / std::log (10000.0);
    return static_cast<float> (scalar <= 64.0 ? scalar / 128.0 : (scalar - 1.0) / 126.0);
}

// The stereo output gain follows voice summing. Its middle controller step
// holds exactly half gain throughout the interval [64, 65).
inline float masterLevelFromNormalized (float position) noexcept
{
    const float scalar = detail::controlScalar (position);
    if (scalar >= 64.0f && scalar < 65.0f)
        return 0.5f;
    const float amount = scalar * (1.0f / 127.0f);
    return 2.0f * (amount * amount);
}

inline float panFromNormalized (float position) noexcept
{
    const float scalar = detail::controlScalar (position);
    if (scalar >= 63.9999f && scalar < 64.0001f)
        return 0.5f;
    return scalar * (1.0f / 127.0f);
}

// A quarter-cycle of the measured waveform sets each channel's settled gain.
inline Stereo panGains (float level, float pan) noexcept
{
    const float rightPhase = std::clamp (pan, 0.0f, 1.0f) * 0.25f;
    return { vco::sineWaveAtPhase (0.25f - rightPhase) * level,
             vco::sineWaveAtPhase (rightPhase) * level };
}

inline Stereo apply (float input, float envelope, float envelopeDepth, Stereo gains,
                     bool enabled = true) noexcept
{
    if (! enabled)
        return {};

    const float amplitude = std::fma (envelope, envelopeDepth, 1.0f - envelopeDepth);
    const float sample = input * amplitude;
    return { sample * gains.left, sample * gains.right };
}

// The graph feeds its stereo output at quarter level and restores that gain
// after shaping. Its full four-frame groups round the slope product before
// adding the offset. The final one to three frames use a fused multiply-add.
inline float hostOutputSample (float input, bool scalarTail = false) noexcept
{
    const float magnitude = std::abs (input * 0.25f);
    if (! (static_cast<double> (magnitude) > 1.0e-9))
        return 0.0f;
    if (static_cast<double> (magnitude) <= 0.7)
        return input;

    constexpr auto slope = std::bit_cast<float> (std::uint32_t { 0x3f8e38e4 });
    constexpr auto offset = std::bit_cast<float> (std::uint32_t { 0x3e638e38 });
    const float knee = scalarTail ? std::fma (magnitude, slope, offset)
                                  : std::fma (magnitude, slope, 0.0f) + offset;
    const float cube = (knee * knee) * knee;
    return std::copysign (4.0f * (1.0f - 0.3f / cube), input);
}
}
