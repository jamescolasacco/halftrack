#include "Session.h"
#include <juce_cryptography/juce_cryptography.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace halftrack
{
namespace
{
constexpr int sampleRate = 48000;
constexpr int frameCount = 8 * sampleRate;

void checkWave (const juce::File& file, int depth)
{
    juce::WavAudioFormat format;
    auto stream = file.createInputStream();
    if (! stream)
        throw std::runtime_error (("Cannot open " + file.getFullPathName()).toStdString());
    std::unique_ptr<juce::AudioFormatReader> reader (format.createReaderFor (stream.release(), true));
    if (! reader || reader->sampleRate != sampleRate || reader->numChannels != 2
        || reader->bitsPerSample != static_cast<unsigned int> (depth) || reader->usesFloatingPointData != (depth == 32) || reader->lengthInSamples != frameCount)
        throw std::runtime_error ((file.getFullPathName() + " must be an eight-second stereo 48 kHz WAV at the requested bit depth").toStdString());
}

void requireSuccess (const juce::Result& result)
{
    if (result.failed())
        throw std::runtime_error (result.getErrorMessage().toStdString());
}
}

int renderCrossfadeFixture (const juce::File& source, const juce::File& outputDirectory, int bits)
{
    try
    {
        checkWave (source, 24);
        std::error_code error;
        if (! std::filesystem::create_directory (std::filesystem::u8path (outputDirectory.getFullPathName().toRawUTF8()), error))
            throw std::runtime_error ("Choose a new output directory inside an existing folder: " + outputDirectory.getFullPathName().toStdString()
                                      + (error ? " (" + error.message() + ")" : " (already exists)"));

        Session session (false);
        session.setTempo (120);
        requireSuccess (session.importAudio (source, 0));
        const auto state = session.snapshot();
        const auto& track = state.tracks.at (0);
        const auto& clip = track.clips.at (0);
        requireSuccess (session.setAudioClipWarp (clip.id, {}));
        requireSuccess (session.setAudioClipSettings (clip.id, {})); // Unity clip gain, zero fades and transposition.
        requireSuccess (session.setMasterGain (0));
        requireSuccess (session.setTrackPan (0, 0));
        requireSuccess (session.setCrossfadeCurve (Session::CrossfadeCurve::constantPower));
        requireSuccess (session.setCrossfader (0));

        Session::AudioExportSettings settings;
        settings.sampleRate = sampleRate;
        settings.bitDepth = bits;
        settings.timeRange = juce::Range<double> (0.0, static_cast<double> (frameCount) / sampleRate);

        struct Render { const char* filename; float trackDb; Session::CrossfadeAssign side; };
        const Render renders[] {
            { "Unity-halftrack.wav", 0, Session::CrossfadeAssign::none },
            { "Side-A-minus69-halftrack.wav", -69, Session::CrossfadeAssign::a },
            { "Side-A-minus65-halftrack.wav", -65, Session::CrossfadeAssign::a }
        };
        std::cout << "Source " << source.getFullPathName() << " (SHA-256 " << juce::SHA256 (source).toHexString() << ")\n";
        for (const auto& render : renders)
        {
            const auto file = outputDirectory.getChildFile (render.filename);
            requireSuccess (session.setTrackGain (0, render.trackDb));
            requireSuccess (session.setTrackCrossfade (track.id, render.side));
            requireSuccess (session.exportAudio (file, settings));
            checkWave (file, bits);
            std::cout << "Exported " << file.getFullPathName() << " (SHA-256 " << juce::SHA256 (file).toHexString() << ")\n";
        }
        return 0;
    }
    catch (const std::exception& failure)
    {
        std::cerr << "Crossfade render fixture: " << failure.what() << std::endl;
        return 1;
    }
}
}
