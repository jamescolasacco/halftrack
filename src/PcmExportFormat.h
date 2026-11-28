#pragma once
#include "PcmDither.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace halftrack
{
// JUCE's standard integer export rounds a float to a 32-bit integer first,
// then drops the low bits for PCM16/24. Quantize at the file's actual depth here.
class PcmExportWriter final : public juce::AudioFormatWriter
{
public:
    PcmExportWriter (std::unique_ptr<juce::AudioFormatWriter> containerWriter, ExportDither mode, std::uint32_t seed)
        : AudioFormatWriter (nullptr, containerWriter->getFormatName(), containerWriter->getSampleRate(),
                             static_cast<unsigned> (containerWriter->getNumChannels()), containerWriter->getBitsPerSample()),
          container (std::move (containerWriter)), scale (static_cast<float> (1 << (bitsPerSample - 1))),
          alignment (1 << (32 - bitsPerSample)), dither (mode, static_cast<int> (bitsPerSample), seed),
          ditherEnabled (mode != ExportDither::none), packed (numChannels * blockSize), planes (numChannels + 1, nullptr)
    {
        // The outer writer accepts original mix floats. The wrapped writer
        // owns the stream and writes the container header and encoded integer samples.
        usesFloatingPointData = true;
    }

    bool write (const int** data, int frames) override
    {
        unsigned channels = 0;
        while (channels < numChannels && data[channels] != nullptr)
        {
            planes[channels] = packed.data() + channels * blockSize;
            ++channels;
        }
        planes[channels] = nullptr;
        for (int start = 0; start < frames;)
        {
            const auto count = std::min (blockSize, frames - start);
            if (ditherEnabled)
            {
                for (int frame = 0; frame < count; ++frame)
                {
                    for (unsigned channel = 0; channel < channels; ++channel)
                    {
                        const float sample = reinterpret_cast<const float*> (data[channel])[start + frame];
                        if (! std::isfinite (sample)) return false;
                        packed[channel * blockSize + frame] = quantize (dither.apply (sample));
                    }
                    // The source recorder advances both channels even for a one-channel file.
                    if (channels == 1) dither.apply (0.0f);
                }
            }
            else for (unsigned channel = 0; channel < channels; ++channel)
            {
                const auto* samples = reinterpret_cast<const float*> (data[channel]) + start;
                auto* codes = packed.data() + channel * blockSize;
                for (int frame = 0; frame < count; ++frame)
                {
                    const auto sample = samples[frame];
                    if (! std::isfinite (sample)) return false;
                    codes[frame] = quantize (sample);
                }
            }
            if (! container->write (planes.data(), count)) return false;
            start += count;
        }
        return true;
    }

    bool flush() override { return container->flush(); }

private:
    int quantize (float sample) const noexcept
    {
        const auto scaled = std::clamp (sample * scale, -scale, scale - 1.0f);
        // Round the signed half-step in float before truncation, including immediately below half a code.
        const float biased = scaled + std::copysign (0.5f, scaled);
        return static_cast<int> (biased) * alignment;
    }

    static constexpr int blockSize = 512;
    std::unique_ptr<juce::AudioFormatWriter> container;
    const float scale;
    const int alignment;
    PcmDither dither;
    const bool ditherEnabled;
    std::vector<int> packed;
    std::vector<const int*> planes;
};

template <typename ContainerFormat>
class PcmExportFormat final : public ContainerFormat
{
public:
    PcmExportFormat (ExportDither shape, std::uint32_t initialSeed) : mode (shape), seed (initialSeed) {}

    std::unique_ptr<juce::AudioFormatWriter> createWriterFor (std::unique_ptr<juce::OutputStream>& stream,
                                                             const juce::AudioFormatWriterOptions& options) override
    {
        auto writer = ContainerFormat::createWriterFor (stream, options);
        if (writer && (options.getBitsPerSample() == 16 || options.getBitsPerSample() == 24))
            return std::make_unique<PcmExportWriter> (std::move (writer), mode, seed);
        return writer;
    }

private:
    ExportDither mode;
    std::uint32_t seed;
};
}
