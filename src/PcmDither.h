#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace halftrack
{
enum class ExportDither { none, rectangular, triangular };

// One recorder stream is shared by both channels and continues across write blocks.
class PcmDither
{
public:
    PcmDither (ExportDither shape, int bits, std::uint32_t seed) noexcept
        : mode (shape), amplitude ((bits == 16 ? 0x1p-15f : 0x1p-23f)
                                  * (shape == ExportDither::triangular ? 0.5f : 1.0f)), generator (seed) {}

    float apply (float sample) noexcept
    {
        if (mode == ExportDither::none) return sample;
        const float first = draw();
        const float noise = mode == ExportDither::triangular ? first - draw() : first;
        return std::fma (noise, amplitude, sample);
    }

    std::uint32_t state() const noexcept { return generator; }

private:
    float draw() noexcept
    {
        generator = generator * 1664525u + 1013904223u;
        const auto unit = std::bit_cast<float> (0x3f800000u | (generator & 0x007fffffu));
        return std::fma (unit, 2.0f, -3.0f);
    }

    ExportDither mode;
    float amplitude;
    std::uint32_t generator;
};
}
