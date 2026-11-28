#pragma once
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
    explicit PcmExportWriter (std::unique_ptr<juce::AudioFormatWriter> containerWriter)
        : AudioFormatWriter (nullptr, containerWriter->getFormatName(), containerWriter->getSampleRate(),
                             static_cast<unsigned> (containerWriter->getNumChannels()), containerWriter->getBitsPerSample()),
          container (std::move (containerWriter)), scale (static_cast<float> (1 << (bitsPerSample - 1))),
          alignment (1 << (32 - bitsPerSample)), packed (numChannels * blockSize), planes (numChannels + 1, nullptr)
    {
        // The outer writer accepts original mix floats. The wrapped writer
        // owns the stream and writes the container header and encoded integer samples.
        usesFloatingPointData = true;
    }

    bool write (const int** data, int frames) override
    {
        for (int start = 0; start < frames;)
        {
            const auto count = std::min (blockSize, frames - start);
            unsigned channel = 0;
            for (; channel < numChannels && data[channel] != nullptr; ++channel)
            {
                const auto* samples = reinterpret_cast<const float*> (data[channel]) + start;
                auto* codes = packed.data() + channel * blockSize;
                planes[channel] = codes;
                for (int frame = 0; frame < count; ++frame)
                {
                    const auto sample = samples[frame];
                    if (! std::isfinite (sample)) return false;
                    const auto scaled = std::clamp (sample * scale, -scale, scale - 1.0f);
                    // The signed half-step addition is rounded to float before truncation.
                    // At silence this also rounds the float immediately below half a code up.
                    const float biased = scaled + std::copysign (0.5f, scaled);
                    codes[frame] = static_cast<int> (biased) * alignment;
                }
            }
            planes[channel] = nullptr;
            if (! container->write (planes.data(), count)) return false;
            start += count;
        }
        return true;
    }

    bool flush() override { return container->flush(); }

private:
    static constexpr int blockSize = 512;
    std::unique_ptr<juce::AudioFormatWriter> container;
    const float scale;
    const int alignment;
    std::vector<int> packed;
    std::vector<const int*> planes;
};

template <typename ContainerFormat>
class PcmExportFormat final : public ContainerFormat
{
public:
    std::unique_ptr<juce::AudioFormatWriter> createWriterFor (std::unique_ptr<juce::OutputStream>& stream,
                                                             const juce::AudioFormatWriterOptions& options) override
    {
        auto writer = ContainerFormat::createWriterFor (stream, options);
        if (writer && (options.getBitsPerSample() == 16 || options.getBitsPerSample() == 24))
            return std::make_unique<PcmExportWriter> (std::move (writer));
        return writer;
    }
};
}
