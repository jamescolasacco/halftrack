#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace halftrack
{
// JUCE's standard integer export rounds a float to a 32-bit integer first,
// then drops the low bits for PCM16/24. Quantize at the file's actual depth here.
class ExportWavFormat final : public juce::WavAudioFormat
{
    class PcmWriter final : public juce::AudioFormatWriter
    {
    public:
        explicit PcmWriter (std::unique_ptr<juce::AudioFormatWriter> wavWriter)
            : AudioFormatWriter (nullptr, wavWriter->getFormatName(), wavWriter->getSampleRate(),
                                 static_cast<unsigned> (wavWriter->getNumChannels()), wavWriter->getBitsPerSample()),
              wav (std::move (wavWriter)), scale (static_cast<float> (1 << (bitsPerSample - 1))),
              alignment (1 << (32 - bitsPerSample)), packed (numChannels * blockSize), planes (numChannels + 1, nullptr)
        {
            // The outer writer accepts original mix floats. The wrapped writer
            // owns the stream and writes the WAV header and packed integer bytes.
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
                        codes[frame] = static_cast<int> (std::round (scaled)) * alignment;
                    }
                }
                planes[channel] = nullptr;
                if (! wav->write (planes.data(), count)) return false;
                start += count;
            }
            return true;
        }

        bool flush() override { return wav->flush(); }

    private:
        static constexpr int blockSize = 512;
        std::unique_ptr<juce::AudioFormatWriter> wav;
        const float scale;
        const int alignment;
        std::vector<int> packed;
        std::vector<const int*> planes;
    };

public:
    std::unique_ptr<juce::AudioFormatWriter> createWriterFor (std::unique_ptr<juce::OutputStream>& stream,
                                                             const juce::AudioFormatWriterOptions& options) override
    {
        auto writer = WavAudioFormat::createWriterFor (stream, options);
        if (writer && (options.getBitsPerSample() == 16 || options.getBitsPerSample() == 24))
            return std::make_unique<PcmWriter> (std::move (writer));
        return writer;
    }
};
}
