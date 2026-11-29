#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace halftrack::instruments::filter24
{
inline float controlValue (float position, float minimum, float maximum) noexcept
{
    const float u = std::clamp (position, 0.0f, 1.0f);
    if (u == 1.0f) return maximum;
    const float scalar = u <= .5f ? u * 128.0f : std::fma (126.0f, u, 1.0f);
    const float ratio = maximum / minimum;
    const float exponent = (scalar * (1.0f / 127.0f)) * std::log (ratio);
    const float fraction = (std::exp (exponent) - 1.0f) / (ratio - 1.0f);
    return std::fma (maximum - minimum, fraction, minimum);
}

inline float controlPosition (float value, float minimum, float maximum) noexcept
{
    if (value <= minimum) return 0.0f;
    if (value >= maximum) return 1.0f;
    const double scalar = 127.0 * std::log (static_cast<double> (value) / minimum)
                                / std::log (static_cast<double> (maximum) / minimum);
    return static_cast<float> (scalar <= 64.0 ? scalar / 128.0 : (scalar - 1.0) / 126.0);
}

inline float roundedProduct (float left, float right) noexcept
{
    // This particular eight-frame path rounds intermediate products independently.
    volatile float product = left * right;
    return product;
}

struct Coefficients
{
    float a, b, d, inputLow, inputBand;

    static Coefficients from (float rate, float cutoffHz, float q) noexcept
    {
        const float cutoff = cutoffHz < 10.0f ? 10.0f : std::min (cutoffHz, .49f * rate);
        const float tangent = std::tan ((cutoff * std::numbers::pi_v<float>) / rate);
        const float damping = 1.0f / std::min (100.0f, std::sqrt (q));
        const float square = roundedProduct (tangent, tangent);
        const float damped = roundedProduct (tangent, damping);
        const float denominator = (1.0f + damped) + square;
        const float inverse = 1.0f / denominator;
        const float bandInput = inverse * tangent;
        return { inverse * ((1.0f + damped) - square), bandInput + bandInput,
                 inverse * ((1.0f - square) - damped), inverse * square, bandInput };
    }
};

enum class Arithmetic { fused, separateProducts, tail };

// The reference filter groups eight frames and then renders any partial group.
inline Arithmetic arithmeticForFrame (int frame, int frames) noexcept
{
    if (frame >= frames / 8 * 8 || frame % 8 == 7) return Arithmetic::tail;
    return frame % 8 == 6 ? Arithmetic::separateProducts : Arithmetic::fused;
}

// The graph evaluates cutoff and resonance at approximately one-millisecond
// intervals. Each input block distributes its frames into these sub-blocks.
inline int controlBlockWidth (int frames, float rate) noexcept
{
    if (frames <= 0) return 1;
    const int nominal = std::max (1, static_cast<int> (rate * .001f));
    const int count = 1 + (frames - 1) / nominal;
    return 2 + (frames - 1) / count;
}

class LowPass
{
public:
    float next (float input, const Coefficients& c, Arithmetic order) noexcept
    {
        for (auto& state : sections)
        {
            const auto [low, band] = state;
            const float output = std::fma (c.inputLow, input, std::fma (c.b, band, (c.a + 1.0f) * low));
            if (order == Arithmetic::separateProducts)
            {
                state[0] = (roundedProduct (c.a, low) + roundedProduct (c.b, band)) + roundedProduct (c.inputLow, input);
                state[1] = (roundedProduct (-c.b, low) + roundedProduct (c.d, band)) + roundedProduct (c.inputBand, input);
            }
            else
            {
                state[0] = std::fma (c.inputLow, input, std::fma (c.b, band, c.a * low));
                const float feedback = order == Arithmetic::tail ? std::fma (-c.b, low, c.d * band)
                                                                : std::fma (c.d, band, -c.b * low);
                state[1] = std::fma (c.inputBand, input, feedback);
            }
            input = output;
        }
        return input;
    }

    void reset() noexcept { sections = {}; }

private:
    std::array<std::array<float, 2>, 2> sections {};
};
}
