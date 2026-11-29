#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace halftrack::instruments::vco
{
// A running source latches its pitch input once every 41 frames. The 40
// intervening frames interpolate the period in samples, not the frequency.
struct SourcePitchClock
{
    bool controlDue() const noexcept { return countdown == 0; }
    float currentPeriod() const noexcept { return current; }
    void reset (float basePeriod) noexcept
    {
        current = target = basePeriod;
        remaining = 0;
    }

    float advance (float wantedPeriod) noexcept
    {
        if (remaining > 0)
            current = --remaining == 0 ? target : current + step;
        if (countdown == 0)
        {
            countdown = 40;
            target = wantedPeriod;
            remaining = current == target ? 0 : 40;
            step = (target - current) / 40.0f;
        }
        else --countdown;
        return current;
    }

private:
    float current = 1.0f, target = 1.0f, step = 0.0f;
    int remaining = 0, countdown = 0;
};

inline float keyVoltage (double midiNote) noexcept
{
    return static_cast<float> (midiNote - 60.0) * (1.0f / 12.0f);
}

inline float keyboardVoltage (float key, float bentKey) noexcept
{
    // Neutral key tracking pivots around A4. The performance output carries
    // the difference between this result and the original key into the bent input.
    const float centered = key - 0.75f;
    const float tracked = centered + 0.75f;
    return (tracked - key) + bentKey;
}

inline float sampleRateOctaves (double sampleRate) noexcept
{
    const auto rate = static_cast<float> (sampleRate);
    if (rate == 0.0f || ! std::isfinite (rate)) return static_cast<float> (std::log2 (sampleRate));
    return static_cast<float> (static_cast<double> (std::log (rate)) * std::numbers::log2e);
}

// The oscillator approximates 2 raised to a fractional octave with a cubic,
// then applies the whole-octave shift. Its tuning error varies with pitch and rate.
inline float ratio (float octaves) noexcept
{
    float whole;
    float fraction = std::modf (octaves, &whole);
    if (fraction < 0.0f) { fraction += 1.0f; whole -= 1.0f; }
    const float r = static_cast<float> (static_cast<double> (fraction) * std::numbers::ln2);
    constexpr auto cubic = std::bit_cast<float> (std::uint32_t { 0x3e4cdd94 });
    const float mantissa = std::fma (r * r, std::fma (r, cubic, 0.5f), r + 1.0f);
    return std::ldexp (mantissa, static_cast<int> (whole));
}

// Static oscillator tuning sets the reference period in samples; MIDI-derived
// pitch is a separate input to the same approximation.
enum class TuneUpdate { octave, semitone, fineOrReset };
inline float basePeriod (float rateOctaves, int octave, int semitone, float fineOctaves,
                         TuneUpdate update = TuneUpdate::octave) noexcept
{
    constexpr auto negativeMiddleC = std::bit_cast<float> (std::uint32_t { 0xc1008073 });
    constexpr float negativeSemitone = -1.0f / 12.0f;
    // Each parameter handler evaluates the three offsets in a different order.
    // Keeping those operations in float matters when several controls are nonzero.
    if (update == TuneUpdate::octave)
        return ratio (std::fma (static_cast<float> (semitone), negativeSemitone,
                                ((rateOctaves + negativeMiddleC) - static_cast<float> (octave)) - fineOctaves));
    if (update == TuneUpdate::semitone)
        return ratio (((std::fma (static_cast<float> (semitone), negativeSemitone, negativeMiddleC)
                        + rateOctaves) - fineOctaves) - static_cast<float> (octave));
    const float untuned = (rateOctaves + negativeMiddleC) - fineOctaves;
    return ratio (std::fma (static_cast<float> (semitone), negativeSemitone, untuned) - static_cast<float> (octave));
}

inline float period (float base, float keyRatio) noexcept { return base / keyRatio; }
}
