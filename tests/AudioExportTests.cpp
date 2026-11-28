#include "Session.h"
#include "NativeEffects.h"
#include "PcmDitherTests.h"
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <bit>
#include <cstdint>
#include <set>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace halftrack
{
juce::Result runRangeExportTaskCancellationTests (const juce::File&);
namespace
{
void check (bool value, const juce::String& message)
{
    if (! value) throw std::runtime_error (message.toStdString());
    std::cout << "PASS audio export: " << message << std::endl;
}
void ok (const juce::Result& result, const juce::String& message)
{
    check (result.wasOk(), message + (result.failed() ? ": " + result.getErrorMessage() : ""));
}
juce::AudioBuffer<float> read (const juce::File& file, Session::ExportFormat format, double rate, int bits, int samples, int channels = 2)
{
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file.createInputStream()));
    check (reader && reader->sampleRate == rate && reader->bitsPerSample == (unsigned) bits
        && reader->numChannels == (unsigned) channels && reader->lengthInSamples == samples, "container retains rate, depth, channel count and exact duration");
    juce::FileInputStream header (file);
    char bytes[12] {}; check (header.read (bytes, 12) == 12, "read actual container header");
    const auto tag = juce::String::fromUTF8 (bytes, 4);
    check ((format == Session::ExportFormat::wav && tag == "RIFF" && juce::String::fromUTF8 (bytes + 8, 4) == "WAVE")
        || (format == Session::ExportFormat::aiff && tag == "FORM" && juce::String::fromUTF8 (bytes + 8, 3) == "AIF")
        || (format == Session::ExportFormat::flac && tag == "fLaC"), "selected format writes its real container, not a renamed WAV");
    juce::AudioBuffer<float> result (channels, samples);
    check (reader->read (&result, 0, samples, 0, true, true), "decode all exported frames");
    return result;
}
void compare (const juce::AudioBuffer<float>& actual, const juce::AudioBuffer<float>& expected, double gain, double tolerance)
{
    check (actual.getNumChannels() == expected.getNumChannels() && actual.getNumSamples() >= expected.getNumSamples(), "render includes every source channel and frame");
    double worst = 0;
    for (int channel = 0; channel < actual.getNumChannels(); ++channel)
        for (int n = 0; n < actual.getNumSamples(); ++n)
        {
            const double value = actual.getSample (channel, n);
            if (! std::isfinite (value)) throw std::runtime_error ("Nonfinite exported frame");
            if (n >= expected.getNumSamples() && value != 0) throw std::runtime_error ("Nonzero dry export tail");
            const double reference = n < expected.getNumSamples() ? expected.getSample (channel, n) * gain : 0;
            worst = std::max (worst, std::abs (value - reference));
        }
    check (worst <= tolerance, "every exported frame follows the independent mix oracle; error=" + juce::String (worst, 10));
}
juce::AudioBuffer<float> slice (const juce::AudioBuffer<float>& source, int start, int count)
{
    juce::AudioBuffer<float> result (source.getNumChannels(), count);
    for (int channel = 0; channel < source.getNumChannels(); ++channel)
        result.copyFrom (channel, 0, source, channel, start, count);
    return result;
}
void writeFloat (const juce::File& file, const juce::AudioBuffer<float>& source, double rate = 48000)
{
    juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate)
        .withNumChannels (source.getNumChannels()).withBitsPerSample (32)
        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check (writer && writer->isFloatingPoint() && writer->writeFromAudioSampleBuffer (source, 0, source.getNumSamples()), "write generated floating-point fixture");
}
Session::AudioExportSettings rangeSettings (double start, double end, double rate = 48000)
{
    Session::AudioExportSettings settings; settings.sampleRate = rate; settings.bitDepth = 32;
    settings.timeRange = juce::Range<double> (start, end); return settings;
}

void pcmQuantization (const juce::File& root, int bits)
{
    // The 98 levels of a float input rendered by the reference with dithering off.
    struct Probe { float level; int code; };
    std::vector<Probe> probes;
    const int fullScale = 1 << (bits - 1);
    const float scale = static_cast<float> (fullScale);
    const int largeCode = bits == 16 ? 30001 : 600001;
    const auto label = "PCM" + juce::String (bits);
    for (const int base : { -largeCode, -90, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 90, largeCode })
        for (float fraction : { 0.0f, .125f, .375f, .5f, .625f, .875f })
        {
            const bool roundUp = base < 0 ? fraction > .5f : fraction >= .5f;
            probes.push_back ({ (static_cast<float> (base) + fraction) / scale, base + static_cast<int> (roundUp) });
        }
    for (const auto& probe : std::initializer_list<Probe> {
             { -1, -fullScale }, { -1 + 1 / scale, 1 - fullScale }, { 1 - 1 / scale, fullScale - 1 }, { 1, fullScale - 1 },
             { 1.125f, fullScale - 1 }, { -1.125f, -fullScale }, { .5f, fullScale / 2 }, { -.5f, -fullScale / 2 } })
        probes.push_back (probe);

    // The host ran each of these IEEE inputs, including both neighbors of each half step.
    // The fixed digest covers one signed output code per input in the order generated below.
    juce::MemoryOutputStream boundaryCodes;
    std::set<std::uint32_t> seen;
    const float belowHalf = std::nextafter (0.5f / scale, 0.0f);
    const auto addBoundary = [&] (std::uint32_t word)
    {
        if (! seen.insert (word).second) return;
        const float inputValue = std::bit_cast<float> (word);
        const int magnitude = std::abs (inputValue) == belowHalf ? 1
            : static_cast<int> (std::round (std::abs (static_cast<double> (inputValue)) * scale));
        const int code = std::clamp (std::signbit (inputValue) ? -magnitude : magnitude, -fullScale, fullScale - 1);
        probes.push_back ({ inputValue, code });
        boundaryCodes.writeInt (code);
    };
    for (const int base : { 0, 1, 2, 3, 4, 7, 8, 9, 15, 16, 31, 32, 127, 128, 255, 256, 1023, 1024,
                            8191, 8192, fullScale / 2 - 1, fullScale / 2, fullScale - 3, fullScale - 2, fullScale - 1, fullScale })
        for (const double fraction : { 0.0, 0.5 })
        {
            const auto center = std::bit_cast<std::int32_t> (static_cast<float> ((base + fraction) / scale));
            for (int offset = -4; offset <= 4; ++offset)
            {
                if (center + offset < 0) continue;
                const auto word = static_cast<std::uint32_t> (center + offset);
                addBoundary (word);
                addBoundary (word | 0x80000000u);
            }
        }
    addBoundary (std::bit_cast<std::uint32_t> (1.125f));
    addBoundary (std::bit_cast<std::uint32_t> (-1.125f));
    const auto expectedDigest = bits == 16 ? "7b0c1db80f899bffe07dd1cd81824c56495de1c415566b4adae6f6cca5036a8f"
                                           : "f5376913ce7c8d4a944889afb1d22db669dbc164b8b218ffc6d31b984a7b94ee";
    check (juce::SHA256 (boundaryCodes.getData(), boundaryCodes.getDataSize()).toHexString() == expectedDigest,
           label + " boundary expectations match the original exported sample codes");
    constexpr int hold = 64;
    const int frames = hold * static_cast<int> (probes.size());
    juce::AudioBuffer<float> signal (2, frames);
    const auto at = [&] (int channel, int frame) -> const Probe&
    {
        const auto step = static_cast<size_t> (frame / hold);
        return probes[channel == 0 ? step : probes.size() - 1 - step];
    };
    for (int channel = 0; channel < 2; ++channel)
        for (int frame = 0; frame < frames; ++frame)
            signal.setSample (channel, frame, at (channel, frame).level);
    const auto input = root.getChildFile (label + "-float-source.wav");
    writeFloat (input, signal);
    Session session (false);
    ok (session.importAudio (input, 0), "import the signed " + label + " rounding and clipping probe");
    const auto clip = session.snapshot().tracks.at (0).clips.at (0).id;
    ok (session.setAudioClipWarp (clip, {}), "play the float probe at native speed");
    ok (session.setAudioClipSettings (clip, {}), "keep the probe at unity through both clip edges");
    using Format = Session::ExportFormat;
    for (const auto format : { Format::wav, Format::aiff, Format::flac })
    {
        const juce::String extension = format == Format::wav ? "wav" : format == Format::aiff ? "aif" : "flac";
        for (const bool selected : { false, true })
        {
            Session::AudioExportSettings settings;
            settings.bitDepth = bits;
            settings.format = format;
            const int first = selected ? 137 : 0, last = selected ? frames - 39 : frames;
            if (selected) settings.timeRange = juce::Range<double> (first / 48000.0, last / 48000.0);
            const auto output = root.getChildFile (label + (selected ? "-range." : "-full.") + extension);
            ok (session.exportAudio (output, settings), "export " + label + " from the session");
            const auto result = read (output, format, 48000, bits, last - first);
            for (int channel = 0; channel < 2; ++channel)
                for (int frame = first; frame < last; ++frame)
                    if (result.getSample (channel, frame - first) * scale != at (channel, frame).code)
                        throw std::runtime_error (label.toStdString() + " quantization mismatch at source frame " + std::to_string (frame));
            check (true, juce::String (selected ? "selected frames match the captured " : "the full mix matches the captured ") + label + " codes in " + extension);
        }
    }
}

void pairedDitherExports (const juce::File& root)
{
    constexpr int rate = 48000, frames = 8 * rate;
    juce::AudioBuffer<float> source (2, frames);
    for (int frame = 0; frame < frames; ++frame)
    {
        const auto phase = 2.0 * juce::MathConstants<double>::pi * 997 * frame / rate;
        const float level = static_cast<float> (std::round (4194304.0 * std::sin (phase))) / 8388608.0f;
        for (int ch = 0; ch < 2; ++ch) source.setSample (ch, frame, level);
    }
    const auto input = root.getChildFile ("paired-dither-input.wav");
    writeFloat (input, source);
    Session session (false);
    ok (session.importAudio (input, 0), "import the generated paired dither tone");
    const auto clip = session.snapshot().tracks.at (0).clips.at (0).id;
    ok (session.setAudioClipWarp (clip, {}), "use the original sample clock");
    ok (session.setAudioClipSettings (clip, {}), "render the tone at unity including clip edges");

    using Dither = Session::ExportDither;
    struct Capture { Dither mode; int depth; std::uint32_t hostSeed; bool range; const char* pcmHash; };
    // The first 128 frames identify each capture's noise phase. Its remaining 383,872 frames
    // independently test the prediction. The process seed gives that phase to the real writer.
    const Capture captures[] {
        { Dither::rectangular, 16, 1062063850u, false, "3df66e92f76345e348ef9f34c6d6826e7b13f7c75fe805a8d9ff5a580e791dfb" },
        { Dither::triangular,  16, 1557794411u, true,  "dffba4f70b3e9b0a73e122520418e7c445e0126e2c05220c3b5de1cf12fee2b1" },
        { Dither::rectangular, 24, 1990752343u, true,  "c11a3a7f77e28d47e23b15ec4ad89762d93fe08a922716445d64794ec290941b" },
        { Dither::triangular,  24, 735788249u,  false, "33f11b77698d228e382659d96aad2afea05c324352d24034a9d7fc2abdcc0421" }
    };
    const auto output = root.getChildFile ("paired-dither-output.wav");
    for (const auto& capture : captures)
    {
        Session::AudioExportSettings settings;
        settings.dither = capture.mode;
        settings.bitDepth = capture.depth;
        if (capture.range) settings.timeRange = juce::Range<double> (0, 8);
        Session::seedColourGenerator (capture.hostSeed);
        ok (session.exportAudio (output, settings), "render a seeded full or selected mix");
        const auto result = read (output, Session::ExportFormat::wav, rate, capture.depth, frames);
        juce::MemoryOutputStream pcm;
        const auto scale = static_cast<float> (1 << (capture.depth - 1));
        for (int frame = 0; frame < frames; ++frame)
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto word = static_cast<std::uint32_t> (static_cast<std::int32_t> (result.getSample (ch, frame) * scale));
                for (int shift = 0; shift < capture.depth; shift += 8)
                    pcm.writeByte (static_cast<char> ((word >> shift) & 0xffu));
            }
        check (juce::SHA256 (pcm.getData(), pcm.getDataSize()).toHexString() == capture.pcmHash,
               "all 768,000 decoded samples match the captured dithered export");
    }
}

void rangeExportTests (const juce::File& root, Session& session, const juce::AudioBuffer<float>& source, double masterGain)
{
    using Format = Session::ExportFormat;
    const auto fullFile = root.getChildFile ("range-full.wav"), rangeFile = root.getChildFile ("range-selected.wav");
    for (const double rate : { 44100.0, 48000.0, 96000.0 })
    {
        ok (session.exportWav (fullFile, rate, 32), "render full float reference at selected sample rate");
        const auto full = read (fullFile, Format::wav, rate, 32, static_cast<int> (rate * .25));
        for (const auto frames : { juce::Range<int> (513, 1026), juce::Range<int> (1024, 1025), juce::Range<int> (511, 518) })
        {
            auto settings = rangeSettings ((frames.getStart() + .2) / rate, (frames.getEnd() + .4) / rate, rate);
            ok (session.exportAudio (rangeFile, settings), "round both endpoints to nearest output frame, including one-frame and block-boundary ranges");
            compare (read (rangeFile, Format::wav, rate, 32, frames.getLength()), slice (full, frames.getStart(), frames.getLength()), 1, 0);
        }
    }
    for (const auto format : { Format::wav, Format::aiff, Format::flac })
        for (const bool downmix : { false, true })
        {
            auto settings = rangeSettings (1024.0 / 48000, 4096.0 / 48000);
            settings.format = format; settings.bitDepth = 24; settings.normalizePeak = true; settings.peakCeilingDb = -3; settings.mono = downmix;
            ok (session.exportAudio (rangeFile, settings), "normalize selected window in every container and output channel mode");
            auto expected = slice (source, 1024, 3072);
            if (downmix)
            {
                juce::AudioBuffer<float> mixed (1, 3072);
                for (int n = 0; n < 3072; ++n) mixed.setSample (0, n, .5f * (expected.getSample (0, n) + expected.getSample (1, n)));
                expected = std::move (mixed);
            }
            const double peak = expected.getMagnitude (0, expected.getNumSamples()) * masterGain;
            const double gain = masterGain * std::clamp (std::pow (10.0, -3.0 / 20) / (peak * 1.005 + 2.0 / 32768), 0.0, 100.0);
            compare (read (rangeFile, format, 48000, 24, 3072, downmix ? 1 : 2), expected, gain, 5e-7);
        }
    auto quietAfterLoud = rangeSettings (10240.0 / 48000, 10500.0 / 48000);
    quietAfterLoud.normalizePeak = true; quietAfterLoud.peakCeilingDb = -3;
    ok (session.exportAudio (rangeFile, quietAfterLoud), "normalize quiet selection after a louder event in its rendered prefix");
    const auto quietExpected = slice (source, 10240, 260);
    const double quietGain = masterGain * std::clamp (std::pow (10.0, -3.0 / 20)
        / (quietExpected.getMagnitude (0, 260) * masterGain * 1.005 + 2.0 / 32768), 0.0, 100.0);
    compare (read (rangeFile, Format::wav, 48000, 32, 260), quietExpected, quietGain, 3e-7);
    auto opposite = rangeSettings (10240.0 / 48000, 10500.0 / 48000); opposite.mono = true; opposite.normalizePeak = true;
    ok (session.exportAudio (rangeFile, opposite), "normalize opposite-channel selected mono");
    check (read (rangeFile, Format::wav, 48000, 32, 260, 1).getMagnitude (0, 260) == 0, "selected mono cancellation remains exact silence");
    auto silence = rangeSettings (1, 1.125); silence.normalizePeak = true;
    ok (session.exportAudio (rangeFile, silence), "export empty interval after a nonempty arrangement");
    check (read (rangeFile, Format::wav, 48000, 32, 6000).getMagnitude (0, 6000) == 0, "empty interval retains exact requested silent duration");

    ok (session.addUtility (0), "insert gain before range normalization");
    const auto utility = session.snapshot().tracks[0].plugins[0]; auto driven = utility.utility; driven.gainDb = 24;
    ok (session.setUtilitySettings (utility.id, driven), "drive float intermediate above full scale");
    auto over = rangeSettings (6144.0 / 48000, 9216.0 / 48000);
    ok (session.exportAudio (rangeFile, over), "export unclipped over-range floating point selection");
    const auto overOutput = read (rangeFile, Format::wav, 48000, 32, 3072);
    const auto overSource = slice (source, 6144, 3072);
    const double drivenGain = masterGain * std::pow (10.0, 24.0 / 20);
    compare (overOutput, overSource, drivenGain, 1e-6);
    check (overOutput.getMagnitude (0, 3072) > 1.5f, "intermediate and final float WAV retain samples above 1.0");
    over.normalizePeak = true; over.bitDepth = 24; over.peakCeilingDb = -6;
    ok (session.exportAudio (rangeFile, over), "normalize driven selection before final integer encoding");
    const double peak = overSource.getMagnitude (0, 3072) * drivenGain;
    const double normalized = drivenGain * std::clamp (std::pow (10.0, -6.0 / 20) / (peak * 1.005 + 2.0 / 32768), 0.0, 100.0);
    compare (read (rangeFile, Format::wav, 48000, 24, 3072), overSource, normalized, 5e-7);
    session.undo(); session.undo();

    const auto project = root.getChildFile ("range-history.halftrack");
    ok (session.saveProject (project), "save range history checkpoint");
    ok (session.setTrackPan (0, .3f), "create redo checkpoint before export"); session.undo();
    const auto before = session.snapshot();
    const auto preserved = root.getChildFile ("range-protected.audio");
    check (preserved.replaceWithText ("keep existing audio"), "prepare protected range destination");
    const double nan = std::numeric_limits<double>::quiet_NaN(), infinity = std::numeric_limits<double>::infinity();
    for (const auto range : { juce::Range<double> (-1, 1), juce::Range<double> (0, 0), juce::Range<double> (2, 1),
                             juce::Range<double> (nan, 1), juce::Range<double> (0, infinity), juce::Range<double> (0, nan),
                             juce::Range<double> (0, Session::maximumExportRangeSeconds + 1), juce::Range<double> (0, .1 / 48000) })
    {
        auto invalid = rangeSettings (0, 1); invalid.timeRange = range;
        check (session.exportAudio (preserved, invalid).failed() && preserved.loadFileAsString() == "keep existing audio", "invalid range rejects atomically");
    }
    auto roundedLimit = rangeSettings (0, Session::maximumExportRangeSeconds, 48000.000003);
    check (session.exportAudio (preserved, roundedLimit).failed() && preserved.loadFileAsString() == "keep existing audio", "rounded endpoint cannot cross native timeline limit at fractional rates");
    auto tail = rangeSettings (0, .1); tail.tailSeconds = .001;
    check (session.exportAudio (preserved, tail).failed() && preserved.loadFileAsString() == "keep existing audio", "selected range rejects extra tail");
    bool dispatched = false, guarded = false;
    juce::Timer::callAfterDelay (10, [&]
    {
        dispatched = true; guarded = session.isExporting() && ! session.canUndo() && ! session.canRedo()
            && session.newProject().failed() && session.setTrackPan (0, -.5f).failed()
            && session.exportAudio (root.getChildFile ("nested-range.wav"), rangeSettings (0, 1)).failed();
        session.cancelExport();
    });
    const auto cancelled = session.exportAudio (preserved, rangeSettings (0, 60));
    check (dispatched && guarded && cancelled.failed() && cancelled.getErrorMessage() == "Export cancelled."
        && preserved.loadFileAsString() == "keep existing audio", "selected prefix cancellation preserves destination and blocks reentrant model edits");
    ok (session.exportAudio (rangeFile, rangeSettings (.02, .03)), "successful range export preserves history too");
    const auto after = session.snapshot();
    check (after.projectGeneration == before.projectGeneration && after.projectFile == before.projectFile
        && after.dirty == before.dirty && after.position == before.position && after.tempo == before.tempo
        && after.looping == before.looping && after.loopStart == before.loopStart && after.loopEnd == before.loopEnd
        && after.tracks[0].clips[0].id == before.tracks[0].clips[0].id && session.canRedo(), "range paths preserve project, transport and redo history");
    session.redo(); check (std::abs (session.snapshot().tracks[0].pan - .3f) < 1e-6, "redo remains functional after successful, rejected and cancelled range exports");
    session.undo();
}
void rangeHistoryTests (const juce::File& root)
{
    using Format = Session::ExportFormat;
    juce::AudioBuffer<float> signal (2, 144000); signal.clear();
    for (int n = 0; n < 480; ++n) { signal.setSample (0, n, .25f); signal.setSample (1, n, -.125f); }
    for (int n = 67200; n < 96000; ++n) { signal.setSample (0, n, .125f); signal.setSample (1, n, .0625f); }
    const auto input = root.getChildFile ("range-memory-input.wav"), fullFile = root.getChildFile ("range-memory-full.wav"), selectionFile = root.getChildFile ("range-memory-cut.wav");
    writeFloat (input, signal);
    Session delayed (false); ok (delayed.importAudio (input, 0), "import source crossing selected boundaries");
    ok (delayed.addNativeEffect (0, Session::EffectKind::delay), "insert long effect history");
    auto settings = defaultEffectSettings (Session::EffectKind::delay);
    settings.values[0] = settings.values[1] = 1000; settings.values[2] = 0; settings.values[3] = 1;
    ok (delayed.setNativeEffectSettings (delayed.snapshot().tracks[0].plugins[0].id, settings), "delay preceding impulse by one second");
    ok (delayed.addNativeEffect (0, Session::EffectKind::limiter), "include actual lookahead latency compensation");
    auto limiter = defaultEffectSettings (Session::EffectKind::limiter); limiter.values[1] = 0;
    ok (delayed.setNativeEffectSettings (delayed.snapshot().tracks[0].plugins[1].id, limiter), "keep delay fixture below limiter ceiling");
    ok (delayed.exportWav (fullFile, 48000, 32), "render full delay/latency reference");
    const auto full = read (fullFile, Format::wav, 48000, 32, 144000);
    for (const auto frames : { juce::Range<int> (47000, 49001), juce::Range<int> (48000, 48001), juce::Range<int> (115199, 120001) })
    {
        ok (delayed.exportAudio (selectionFile, rangeSettings (frames.getStart() / 48000.0, frames.getEnd() / 48000.0)), "render exact range with long prehistory and compensated limiter");
        compare (read (selectionFile, Format::wav, 48000, 32, frames.getLength()), slice (full, frames.getStart(), frames.getLength()), 1, 0);
    }
    check (full.getMagnitude (0, 48000, 480) > .2f, "selected delay output requires input one second before selection");
    {
        juce::AudioBuffer<float> monoInput (1, 2048);
        for (int n = 0; n < 2048; ++n) monoInput.setSample (0, n, .125f + static_cast<float> (n % 17) / 65536.0f);
        const auto monoFile = root.getChildFile ("range-mono-source.wav"); writeFloat (monoFile, monoInput);
        Session monoSource (false); ok (monoSource.importAudio (monoFile, 0), "import one-channel source");
        Session::AudioExportSettings fullMono; fullMono.bitDepth = 32; fullMono.mono = true;
        ok (monoSource.exportAudio (fullFile, fullMono), "render full forced-mono reference for mono source");
        const auto reference = read (fullFile, Format::wav, 48000, 32, 2048, 1);
        auto selection = rangeSettings (511.0 / 48000, 1537.0 / 48000); selection.mono = true;
        ok (monoSource.exportAudio (selectionFile, selection), "select mono source through stereo prefix and mono output");
        compare (read (selectionFile, Format::wav, 48000, 32, 1026, 1), slice (reference, 511, 1026), 1, 0);
    }
    Session midi (false); ok (midi.addMidiTrack ("Held note range"), "create held-note fixture");
    const auto track = midi.snapshot().tracks.back().id;
    ok (midi.addMidiClip (track, 0, 6), "create three-second MIDI clip");
    const auto clip = midi.snapshot().tracks.back().clips[0].id;
    ok (midi.addMidiNote (clip, 60, 0, 6, .7f), "start note well before selection");
    ok (midi.exportWav (fullFile, 48000, 32), "render complete held-note reference");
    const auto instrument = read (fullFile, Format::wav, 48000, 32, 144000);
    ok (midi.exportAudio (selectionFile, rangeSettings (.99, 1.01)), "export already-playing instrument without retriggering it");
    const auto selected = read (selectionFile, Format::wav, 48000, 32, 960);
    compare (selected, slice (instrument, 47520, 960), 1, 0);
    check (selected.getMagnitude (0, 960) > .001f, "held-note selected output is audible and retains oscillator/envelope state");
}
}
int runAudioExportTests (const juce::File& artifacts)
{
    try
    {
        using Format = Session::ExportFormat;
        const auto root = artifacts.getChildFile ("audio-export-" + juce::Uuid().toString());
        ok (root.createDirectory(), "create isolated generated fixtures");
        juce::AudioBuffer<float> source (2, 12000); source.clear();
        for (int n = 1024; n < 4096; ++n) source.setSample (0, n, .125f + (n % 17) / 65536.0f);
        for (int n = 6144; n < 9216; ++n) source.setSample (1, n, -.25f - (n % 19) / 65536.0f);
        for (int n = 10240; n < 10500; ++n)
        { source.setSample (0, n, .125f); source.setSample (1, n, -.125f); }
        const auto input = root.getChildFile ("generated.wav");
        {
            juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> stream (input.createOutputStream());
            auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24));
            check (writer && writer->writeFromAudioSampleBuffer (source, 0, 12000), "write exactly representable generated source");
        }
        Session session (false);
        ok (session.importAudio (input, 0), "import stereo source");
        ok (session.setMasterGain (-6), "render through actual master gain");
        const double gain = std::pow (10.0, -6.0 / 20);
        juce::AudioBuffer<float> mono (1, 12000);
        for (int n = 0; n < 12000; ++n) mono.setSample (0, n, .5f * (source.getSample (0, n) + source.getSample (1, n)));
        const auto monoFile = root.getChildFile ("both-channels-mono.wav");
        Session::AudioExportSettings monoSettings { Format::wav, 48000, 24, .25, true };
        ok (session.exportAudio (monoFile, monoSettings), "export complete stereo mix as mono");
        const auto monoRender = read (monoFile, Format::wav, 48000, 24, 24000, 1);
        compare (monoRender, mono, gain, 3e-7);
        check (monoRender.getMagnitude (0, 10240, 260) == 0, "opposite stereo channels cancel exactly in the mono mix");

        for (const auto format : { Format::wav, Format::aiff, Format::flac })
            for (const int bits : { 16, 24, 32 })
            {
                if (format != Format::wav && bits == 32) continue;
                const auto output = root.getChildFile (juce::String ((int) format) + "-" + juce::String (bits) + ".audio");
                ok (session.exportAudio (output, format, 48000, bits, .25), "export selected format and depth with explicit tail");
                const auto actual = read (output, format, 48000, bits, 24000);
                compare (actual, source, gain, bits == 16 ? 1.0 / 32768 : 3e-7);
            }
        for (const auto format : { Format::wav, Format::aiff, Format::flac })
            for (const bool downmix : { false, true })
            {
                const auto& expected = downmix ? mono : source;
                Session::AudioExportSettings settings { format, 48000, 24, .25, downmix, true, -3 };
                const auto file = root.getChildFile (juce::String ((int) format) + (downmix ? "-mono-normalized.audio" : "-stereo-normalized.audio"));
                ok (session.exportAudio (file, settings), "normalize chosen output channels and container");
                const auto result = read (file, format, 48000, 24, 24000, downmix ? 1 : 2);
                const double originalPeak = expected.getMagnitude (0, expected.getNumSamples()) * gain;
                const double ceiling = std::pow (10.0, -3.0 / 20);
                // The pinned engine uses conservative peak headroom and caps boost at 40 dB.
                // Derive expected output from the generated signal, independently of rendered peak metadata.
                const double normalizedGain = gain * std::clamp (ceiling / (originalPeak * 1.005 + 2.0 / 32768), 0.0, 100.0);
                compare (result, expected, normalizedGain, 5e-7);
                const auto peak = result.getMagnitude (0, result.getNumSamples());
                check (peak <= ceiling && peak > ceiling * .98, "normalized peak approaches its ceiling without exceeding it");
                check (std::abs (session.snapshot().masterGainDb + 6) < 1e-4, "normalization leaves the project's master fader unchanged");
            }
        ok (session.setMasterGain (-100), "prepare silent normalized mix");
        const auto silentFile = root.getChildFile ("silent-normalized.flac");
        ok (session.exportAudio (silentFile, { Format::flac, 48000, 24, 0, true, true, -1 }), "normalize silence without inventing signal");
        check (read (silentFile, Format::flac, 48000, 24, 12000, 1).getMagnitude (0, 12000) == 0, "silent mono normalization stays exactly silent");
        session.undo();
        auto invalidPeak = monoSettings; invalidPeak.peakCeilingDb = std::numeric_limits<float>::quiet_NaN();
        const auto protectedPeak = root.getChildFile ("invalid-normalization.wav");
        check (protectedPeak.replaceWithText ("preserve destination"), "prepare invalid normalization destination");
        check (session.exportAudio (protectedPeak, invalidPeak).failed() && protectedPeak.loadFileAsString() == "preserve destination", "nonfinite peak ceiling rejects before filesystem mutation");
        const auto wave = root.getChildFile ("resampled.wav");
        ok (session.exportWav (wave, 44100, 32, .25), "legacy WAV API resamples the complete floating-point mix");
        auto reference = read (wave, Format::wav, 44100, 32, 22050);
        // Compare the decoded containers against the same independently rounded floating mix.
        for (int channel = 0; channel < reference.getNumChannels(); ++channel)
            for (int n = 0; n < reference.getNumSamples(); ++n)
            {
                const float sample = reference.getSample (channel, n);
                const float magnitude = std::floor (std::abs (sample) * 8388608.0f + 0.5f);
                const float code = std::clamp (std::copysign (magnitude, sample), -8388608.0f, 8388607.0f);
                reference.setSample (channel, n, code / 8388608.0f);
            }
        for (const auto format : { Format::aiff, Format::flac })
        {
            const auto output = root.getChildFile (juce::String ((int) format) + "-resampled.audio");
            ok (session.exportAudio (output, format, 44100, 24, .25), "resample new format through the complete mix");
            compare (read (output, format, 44100, 24, 22050), reference, 1, 0);
            const auto protectedFile = root.getChildFile (juce::String ((int) format) + "-protected.audio");
            check (protectedFile.replaceWithText ("existing audio"), "prepare protected export destination");
            check (session.exportAudio (protectedFile, format, 48000, 32).failed()
                && protectedFile.loadFileAsString() == "existing audio", "unsupported depth fails without replacing existing data");
            bool dispatched = false, guarded = false;
            juce::Timer::callAfterDelay (10, [&]
            {
                dispatched = true;
                guarded = session.isExporting() && session.newProject().failed()
                    && session.exportAudio (root.getChildFile ("nested.audio"), format).failed();
                session.cancelExport();
            });
            const auto cancelled = session.exportAudio (protectedFile, format, 48000, 24, 60);
            check (dispatched && guarded && cancelled.failed() && cancelled.getErrorMessage() == "Export cancelled.", "new format honors cancellation and rejects reentrant project/export changes");
            check (protectedFile.loadFileAsString() == "existing audio" && ! root.getChildFile ("nested.audio").exists(), "cancelled export preserves existing audio and creates no nested export");
        }
        const auto rejected = root.getChildFile ("rejected.audio");
        check (session.exportAudio (rejected, static_cast<Format> (999)).failed()
            && session.exportAudio (rejected, Format::flac, std::numeric_limits<double>::quiet_NaN()).failed()
            && session.exportAudio (rejected, Format::aiff, 48000, 24, -1).failed()
            && ! rejected.exists(), "invalid format, rate and tail reject before touching a destination");
        session.undo(); check (std::abs (session.snapshot().masterGainDb) < 1e-4, "export and rejected exports retain edit history");
        session.redo(); check (std::abs (session.snapshot().masterGainDb + 6) < 1e-4, "export retains redo");
        ok (ditherTest::checkDither(), "seeded dither matches 28,784 reference floats and 21,588 mono/stereo signed PCM samples across block sizes");
        pcmQuantization (root, 16);
        pcmQuantization (root, 24);
        pairedDitherExports (root);
        rangeExportTests (root, session, source, gain);
        rangeHistoryTests (root);
        ok (runRangeExportTaskCancellationTests (root), "cancel deterministically during peak scan, between passes, and both output conversion modes");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL audio export: " << error.what() << std::endl;
        return 1;
    }
}
}
