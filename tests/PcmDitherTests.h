#pragma once
#include "PcmExportFormat.h"
#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <bit>
#include <cstdint>
#include <vector>

namespace halftrack::ditherTest
{
inline float inputSample (int frame, int channel, int bits)
{
    const auto unit = std::ldexp (1.f, 1 - bits);
    const auto phase = (frame + 23 * channel) % 64;
    const std::array edges { 0.f, -0.f, .5f * unit, -.5f * unit, 1.5f * unit, -1.5f * unit,
                             0x1p-20f * unit, -0x1p-20f * unit, 1.f, -1.f, 1.0078125f, -1.0078125f,
                             std::bit_cast<float> (0x3f7fffffu), std::bit_cast<float> (0xbf7fffffu) };
    if (phase < static_cast<int> (edges.size())) return edges[static_cast<size_t> (phase)];
    if (phase < 18) return (static_cast<float> (frame % 13 - 6) + .5f) * unit;
    const auto step = (frame * (53 + channel * 37)) % 256;
    const auto triangle = step < 64 ? step : (step < 192 ? 128 - step : step - 256);
    return static_cast<float> (triangle) / 64 * (phase < 42 ? .5f : 1.f / 1024)
           + static_cast<float> (frame % 5 - 2) * unit * .25f;
}

inline void append (std::vector<std::uint8_t>& bytes, std::uint32_t word, int width)
{
    for (int i = 0; i < width; ++i) bytes.push_back (static_cast<std::uint8_t> (word >> (8 * i)));
}

// Capture the signed PCM the real export writer hands to its WAV/AIFF/FLAC container.
class IntegerCapture final : public juce::AudioFormatWriter
{
public:
    IntegerCapture (std::vector<std::uint8_t>& output, int channels, int bits)
        : AudioFormatWriter (nullptr, "PCM capture", 48000, static_cast<unsigned> (channels), static_cast<unsigned> (bits)),
          bytes (output) {}

    bool write (const int** samples, int count) override
    {
        for (int i = 0; i < count; ++i)
            for (unsigned channel = 0; channel < getNumChannels(); ++channel)
            {
                if (samples[channel] == nullptr) return false;
                const auto code = std::bit_cast<std::uint32_t> (samples[channel][i]) >> (32 - getBitsPerSample());
                append (bytes, code, static_cast<int> (getBitsPerSample()) / 8);
            }
        return true;
    }
private:
    std::vector<std::uint8_t>& bytes;
};

inline juce::Result checkDither()
{
    constexpr int measuredFrames = 257, totalFrames = measuredFrames * 3;
    constexpr std::array seeds { 0u, 1u, 0x01234567u, 0x7fffffffu, 0x80000000u, 0xdecafbadu, 0xffffffffu };
    std::vector<std::uint8_t> floats, states, codes;
    for (auto mode : { ExportDither::rectangular, ExportDither::triangular })
        for (int bits : { 16, 24 })
        {
            std::array<std::array<float, totalFrames>, 2> input;
            for (int i = 0; i < totalFrames; ++i)
                for (int channel = 0; channel < 2; ++channel)
                    input[static_cast<size_t> (channel)][static_cast<size_t> (i)] = inputSample (i % measuredFrames, channel, bits);
            for (int channels : { 1, 2 })
                for (auto seed : seeds)
                {
                    PcmDither dither (mode, bits, seed);
                    for (int i = 0; i < measuredFrames; ++i)
                    {
                        // The source draws for right even when only left is stored.
                        for (const auto& plane : input)
                            append (floats, std::bit_cast<std::uint32_t> (dither.apply (plane[static_cast<size_t> (i)])), 4);
                        append (states, dither.state(), 4);
                    }
                    const auto render = [&] (bool split, std::vector<std::uint8_t>& output)
                    {
                        PcmExportWriter writer (std::make_unique<IntegerCapture> (output, channels, bits), mode, seed);
                        constexpr std::array sizes { 7, 1, 119, 257, 31, 6 };
                        size_t block = 0;
                        for (int i = 0; i < totalFrames;)
                        {
                            const int n = std::min (totalFrames - i, split ? sizes[block++ % sizes.size()] : totalFrames);
                            const int* data[] { reinterpret_cast<const int*> (input[0].data() + i),
                                                channels == 1 ? nullptr : reinterpret_cast<const int*> (input[1].data() + i),
                                                nullptr };
                            if (! writer.write (data, n)) return false;
                            i += n;
                        }
                        return true;
                    };
                    std::vector<std::uint8_t> whole, partitioned;
                    if (! render (false, whole) || ! render (true, partitioned) || whole != partitioned)
                        return juce::Result::fail ("Seeded PCM changes with write block size.");
                    const auto byteCount = static_cast<size_t> (measuredFrames * channels * bits / 8);
                    if (whole.size() != 3 * byteCount) return juce::Result::fail ("Unexpected signed PCM length.");
                    codes.insert (codes.end(), whole.begin(), whole.begin() + static_cast<std::ptrdiff_t> (byteCount));
                }
        }
    const auto digest = [] (const auto& b) { return juce::SHA256 (b.data(), b.size()).toHexString(); };
    if (digest (floats) != "49c06bddf2ecbab959270f100b0096124f3d2edc1304d264a81cad63d444e89e")
        return juce::Result::fail ("A dithered float differs from the original 28,784-sample capture.");
    if (digest (states) != "ab509c62fed5fea71ecc170efd024640516f6a54aef1b0256214021bec1504ca")
        return juce::Result::fail ("Dither generator state differs from the original at a frame boundary.");
    if (digest (codes) != "8861de587c740dba315fd96e62453c4eb917039cc340c21d04b3c7c5fffa273c")
        return juce::Result::fail ("Seeded mono/stereo signed PCM differs from the captured dither and quantization.");
    PcmDither bypass (ExportDither::none, 24, 0xffffffffu);
    if (std::bit_cast<std::uint32_t> (bypass.apply (-0.f)) != 0x80000000u || bypass.state() != 0xffffffffu)
        return juce::Result::fail ("Disabled dither changes the sample or advances the generator.");
    return juce::Result::ok();
}
}
