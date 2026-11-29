#include "NativeEffects.h"
#include "MonoKeyPriority.h"
#include "SmartVoicing.h"
#include "NoiseSource.h"
#include "OscillatorPitch.h"
#include "OscillatorSine.h"
#include "VoiceAmplifier.h"
#include "NoiseColorReference.h"
#include "HostedOutputTests.h"
#include "Filter24Reference.h"
#include "UnisonVoicing.h"
#include "VoiceAmplifierClockTests.h"
#include "AmplifierEnvelopeTests.h"
#include <juce_cryptography/juce_cryptography.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <tuple>
#include <iostream>
#include <stdexcept>
#include <vector>

// Native instrument contract tests. Expected signals come from closed forms
// (oscillator, envelope and filter recurrences, Bessel sideband amplitudes)
// or from the documented behaviour, never from calling the voice code under test.
namespace halftrack
{
namespace
{
using Kind = Session::EffectKind;
using Settings = Session::EffectSettings;
using instruments::InstrumentDSP;
constexpr double pi = 3.14159265358979323846, rate = 48000;
void check (bool v, const juce::String& text)
{ if (! v) throw std::runtime_error (text.toStdString()); std::cout << "PASS instruments: " << text << std::endl; }
void ok (const juce::Result& r, const juce::String& text) { check (r.wasOk(), text + (r.failed() ? ": " + r.getErrorMessage() : "")); }
Settings with (Kind kind, std::initializer_list<std::pair<const char*, float>> values)
{
    auto s = defaultEffectSettings (kind);
    // Source/allocator fixtures observe the voice ahead of the optional amplifier.
    if (kind == Kind::polySynth)
    {
        s.values[instruments::poly::ampPathMode] = 0;
        s.values[instruments::poly::filter24Model] = 0;
        s.values[instruments::poly::ampContour] = 0;
    }
    for (const auto& [key, value] : values)
    {
        const auto index = effectParameterIndex (kind, key);
        if (index < 0) throw std::runtime_error (std::string ("unknown test parameter ") + key);
        s.values[(size_t) index] = value;
    }
    if (! validEffectSettings (s)) throw std::runtime_error ("invalid test settings");
    return s;
}
// A bare sine voice: no filter, instant attack, full sustain, fixed level.
Settings pureSine (Kind kind = Kind::polySynth)
{
    if (kind == Kind::fmSynth)
        return with (kind, { { "opAAttack", 0 }, { "opASustain", 1 }, { "opBLevel", 0 }, { "velocityLevel", 0 } }); // Algorithm 1: A is the only carrier.
    if (kind == Kind::wavetableSynth)
        return with (kind, { { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } });
    return with (kind, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } });
}
struct Event { int sample; int type; int a, b; int channel = 1; }; // type 0 on, 1 off, 2 controller, 3 wheel
juce::AudioBuffer<float> play (const Settings& s, const std::vector<Event>& events, int frames, int block = 256,
                               double sampleRate = rate)
{
    InstrumentDSP dsp; dsp.prepare (sampleRate, s.kind); dsp.configure (s);
    juce::AudioBuffer<float> out (2, frames); out.clear();
    size_t next = 0;
    for (int start = 0; start < frames; start += block)
    {
        int position = start; const int end = std::min (frames, start + block);
        while (next < events.size() && events[next].sample < end)
        {
            const auto& e = events[next++];
            dsp.render (out.getWritePointer (0, position), out.getWritePointer (1, position), e.sample - position); position = e.sample;
            if (e.type == 0) dsp.noteOn (e.channel, e.a, e.b / 127.0f);
            else if (e.type == 1) dsp.noteOff (e.channel, e.a);
            else if (e.type == 2) dsp.controlChange (e.channel, e.a, e.b);
            else dsp.pitchWheel (e.channel, e.a);
        }
        dsp.render (out.getWritePointer (0, position), out.getWritePointer (1, position), end - position);
    }
    return out;
}
double amplitudeAt (const juce::AudioBuffer<float>& a, int channel, double frequency, int start, int end)
{
    std::complex<double> sum;
    for (int n = start; n < end; ++n) sum += (double) a.getSample (channel, n) * std::polar (1.0, -2 * pi * frequency * n / rate);
    return 2 * std::abs (sum) / (end - start);
}
double hz (double note) { return 440 * std::pow (2.0, (note - 69) / 12); }

// Independently captured 48 kHz periods, including the oscillator's floating-point pitch approximation.
constexpr double capturedHz (std::uint32_t periodBits) { return rate / std::bit_cast<float> (periodBits); }
constexpr auto polyA2Hz = capturedHz (0x43da22a8u), polyA3Hz = capturedHz (0x435a22a8u);
constexpr auto polyA4Hz = capturedHz (0x42da22a8u), polyA5Hz = capturedHz (0x425a22a8u);

// A Hann window suppresses spectral leakage between notes whose measured periods do not divide the test window.
double windowedLevel (const juce::AudioBuffer<float>& audio, int channel, double frequency, int start, int end)
{
    std::complex<double> sum;
    double totalWeight = 0;
    for (int i = start; i < end; ++i)
    {
        const auto w = .5 - .5 * std::cos (2 * pi * (i - start) / (end - start - 1));
        sum += w * audio.getSample (channel, i) * std::polar (1., -2 * pi * frequency * i / rate);
        totalWeight += w;
    }
    return 2 * std::abs (sum) / totalWeight;
}

void capturedOscillatorPeriods()
{
    namespace pitch = instruments::vco;
    struct Rate { int hz; std::uint32_t octaves; };
    constexpr Rate rates[] { { 32000, 0x416f73da }, { 44100, 0x4176db19 }, { 48000, 0x4178cfdc },
                             { 88200, 0x41836d8d }, { 96000, 0x418467ee }, { 192000, 0x418c67ee } };
    struct Tune { int octave, semitones; float fineCents, inputCents; };
    constexpr Tune settings[] { { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { -1, 0, 0, 0 }, { 0, 7, 0, 0 },
                                { 0, -5, 0, 0 }, { 0, 0, 50, 0 }, { 0, 0, -50, 0 }, { 0, 0, 0, -37.5f },
                                { 0, 0, 0, 37.5f }, { 0, 0, 0, 75 }, { 1, 7, 50, 37.5f }, { -2, -5, -40, -20 } };
    constexpr std::array fineInputs { 0xbe800000u, 0xbde72000u, 0xbc800000u, 0u, 0x3bf20000u,
                                      0x3dc80000u, 0x3e781000u, 0x3d2aaaabu, 0xbd088888u };
    std::vector<std::uint32_t> periods, controls;
    const auto append = [] (auto& words, float value)
    {
        words.push_back (juce::ByteOrder::swapIfBigEndian (std::bit_cast<std::uint32_t> (value)));
    };
    const auto sha = [] (const auto& words)
    {
        return juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString();
    };
    std::vector<std::uint32_t> noteVoltages;
    for (int note = 0; note < 128; ++note)
    {
        const auto raw = pitch::keyVoltage (note);
        append (noteVoltages, raw);
        append (noteVoltages, pitch::keyboardVoltage (raw, raw));
    }
    check (sha (noteVoltages) == "d688bac353f597c91e869b4950ab3cc52b72df28a9ea3eeb8577af4d5322b7c7",
           "all 128 MIDI notes match the measured neutral pitch before and after keyboard tracking");
    for (const auto [sampleRate, capturedRate] : rates)
    {
        const auto measuredRate = std::bit_cast<std::uint32_t> (pitch::sampleRateOctaves (sampleRate));
        // The platform logarithm can differ by one float rounding unit.
        check (measuredRate >= capturedRate - 1 && measuredRate <= capturedRate + 1,
               "oscillator sample-rate conversion at " + juce::String (sampleRate));
        const auto octaves = std::bit_cast<float> (capturedRate);
        for (int note = 0; note < 128; ++note)
            for (const auto t : settings)
            {
                // Signal supplied at the receiver input for this capture, in octaves relative to middle C.
                const float cv = static_cast<float> ((note - 60) / 12.0) + t.inputCents / 1200.f;
                const auto base = pitch::basePeriod (octaves, t.octave, t.semitones, t.fineCents / 1200.f);
                append (periods, base);
                append (periods, pitch::period (base, pitch::ratio (cv)));
            }
        for (const auto [octave, semi] : { std::pair { 0, 0 }, { -2, -5 }, { 1, 7 }, { 1, -5 }, { -2, 7 } })
            for (const auto fine : fineInputs)
                for (const auto event : { pitch::TuneUpdate::octave, pitch::TuneUpdate::semitone,
                                          pitch::TuneUpdate::fineOrReset, pitch::TuneUpdate::fineOrReset })
                    append (controls, pitch::basePeriod (octaves, octave, semi, std::bit_cast<float> (fine), event));
    }
    check (sha (periods) == "762ede86f2f4d41f972888c4bb0cd0b1d44fb1c11fc315ba35caa896f8ab8a8f",
           "9,216 oscillator base and effective period pairs match the measured tuning grid");
    check (sha (controls) == "915496eeb8b3933e115f7988cf87b599844ac7a397733ad8d7e73539c99d138f",
           "270 combined tunings match separate octave, semitone, fine and reset events");
}

// The unit-input source's fundamental was measured over one complete 16,384-frame cycle.
constexpr double polySineLevel = .25 * .6988298576686033;

void capturedSineWaves()
{
    using instruments::vco::SineSource;
    const auto push = [] (auto& words, float x)
    {
        words.push_back (juce::ByteOrder::swapIfBigEndian (std::bit_cast<std::uint32_t> (x)));
    };
    const auto digest = [] (const auto& words)
    {
        return juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString();
    };
    std::vector<std::uint32_t> words;
    for (const auto period : { 0x43485dc2u, 0x42da229fu, 0x425a22a1u, 0x44960000u, 0x41800000u, 0x44800000u })
        for (float initialPhase : { 0.f, .125f, .9375f })
        {
            SineSource source { initialPhase };
            for (int frame = 0; frame < 256; ++frame)
            {
                const auto sample = source.next (std::bit_cast<float> (period));
                push (words, source.phase);
                push (words, sample);
            }
        }
    check (digest (words) == "de6a60a9ee737f8c4359f2acbca4a4c0984d5578914febe302761eee4596961d",
           "4,608 sine samples and post-step phases match six captured periods and three starting phases");
    // These captures start from an already settled note period with synthetic phase zero.
    for (const auto& [period, expected] : { std::pair { 0x42da22a8u, "87d1685263762dc29f12a0d575cca0302d2f89fdbb9d4a7cbe2881c4250bf7b1" },
                                           { 0x435a22a8u, "8302c5b0577149c08024bdda8eff3010b6884f14c1bec30706ee2c66bc9d89eb" },
                                           { 0x43379244u, "bebfc2156398ed9067cf1274ca472012389dbb4bb816e7490d283583f60f43e9" },
                                           { 0x4311aadeu, "bc3807e91acd6a9913376e09f60681bcfd8d356ad7bc6ebdcbd5f46ea88784a5" },
                                           { 0x42f4e015u, "e80f48764a2a54329e3eb60d9cf21821d7911edb9b5ede0739bd278890f6e091" } })
    {
        words.clear();
        SineSource source;
        for (int frame = 0; frame < 4800; ++frame) push (words, .25f * source.next (std::bit_cast<float> (period)));
        check (digest (words) == expected, "settled note period " + juce::String (std::bit_cast<float> (period))
                                     + " reproduces its complete captured sine");
    }
    words.clear();
    const auto middleC = play (pureSine(), { { 0, 0, 60, 127 } }, 4800);
    for (int n = 0; n < middleC.getNumSamples(); ++n) push (words, middleC.getSample (0, n));
    check (digest (words) == "bebfc2156398ed9067cf1274ca472012389dbb4bb816e7490d283583f60f43e9",
           "4,800 middle-C instrument samples match the native source and quarter-scale output");
    words.clear();
    for (const int sr : { 44100, 48000, 96000 })
        for (const float phase : { 0.f, .3125f })
            for (const bool changingPitch : { false, true })
            {
                // The reference module emitted identical PCM for steady and changing gates and both block layouts.
                const auto base = instruments::vco::basePeriod (instruments::vco::sampleRateOctaves (sr),
                                                                 0, 0, 0, instruments::vco::TuneUpdate::fineOrReset);
                SineSource source { phase };
                instruments::vco::SourcePitchClock clock;
                clock.reset (base);
                for (int frame = 0; frame < 257; ++frame)
                {
                    float cv = .75f;
                    if (changingPitch && frame >= 88) cv = frame < 175 ? 1.5f : -.5f;
                    const auto target = instruments::vco::period (base, instruments::vco::ratio (cv));
                    push (words, source.next (clock.advance (target)));
                }
            }
    check (digest (words) == "973b5c71ab152577a77a7916e97ac21492a87cfc099f91cd356a7736324cb032",
           "3,084 distinct source samples match startup, settled notes, and midstream pitch changes");
    // Reference module attack buffers include the initial transition away from middle C.
    for (const auto& [sr, expected] : { std::pair { 44100, "dd806ff57c8f442ed6557b10a4af9127f8c6f1e31828eeac161f7256cd78b010" },
                                      { 48000, "e318d5e5ebd17b45e84da5520b39761bec065307c6162ac3b67fabae5b0427dd" },
                                      { 96000, "ed9b7d76d757f73ed20138e46c9e15ef0cf54f43a15c70d9f97c957be4e72af5" } })
    {
        words.clear();
        const auto attack = play (pureSine(), { { 0, 0, 69, 127 } }, 257, 7, sr);
        for (int n = 0; n < attack.getNumSamples(); ++n) push (words, attack.getSample (0, n));
        check (digest (words) == expected, "Poly Synth A4 onset reproduces the captured 257 frames at " + juce::String (sr) + " Hz");
    }
    constexpr std::array harmonicDb { -37.86045, -52.51984, -54.39265, -58.47612, -62.41417, -65.97593, -69.17247 };
    const auto tone = play (pureSine(), { { 0, 0, 69, 127 } }, 48000);
    const auto fundamental = windowedLevel (tone, 0, polyA4Hz, 0, 48000);
    bool matches = std::abs (fundamental - polySineLevel) < 1e-5;
    for (size_t i = 0; i < harmonicDb.size(); ++i)
    {
        const auto amplitude = windowedLevel (tone, 0, polyA4Hz * (i + 2), 0, 48000);
        matches = matches && std::abs (20 * std::log10 (amplitude / fundamental) - harmonicDb[i]) < .10;
    }
    check (matches, "rendered Poly Synth sine reproduces the captured fundamental and harmonics two through eight");
}

void capturedVoiceAmplifier()
{
    namespace amp = instruments::amplifier;
    std::vector<float> positions;
    for (int n = 0; n <= 1024; ++n) positions.push_back (n / 1024.f);
    positions.insert (positions.end(), { .474311769f, .7f, -.25f, 1.25f });
    for (int offset : { -30, -15, -10, -1, 1, 10, 15, 30 })
        positions.push_back (std::bit_cast<float> (std::bit_cast<std::int32_t> (.5f) + offset));
    const auto append = [] (auto& words, float v)
    {
        words.push_back (juce::ByteOrder::swapIfBigEndian (std::bit_cast<std::uint32_t> (v)));
    };
    const auto sha = [] (const auto& words)
    {
        return juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString();
    };
    std::vector<std::uint32_t> pans, levels, samples;
    double worstLevel = 0;
    for (const auto u : positions)
    {
        const auto level = amp::levelFromNormalized (u);
        append (levels, level);
        append (pans, amp::panFromNormalized (u));
        const auto x = static_cast<double> (std::clamp (u, 0.f, 1.f));
        const auto raw = x <= .5 ? 128 * x : 1 + 126 * x;
        worstLevel = std::max (worstLevel, std::abs (level - .01 * std::pow (200., raw / 127.)));
    }
    check (sha (pans) == "508ce0d02f2b32d834aa1dbaac0a5484756bc513452d47017f59e66d1cab4f35",
           "all 1,037 path pan positions match the original converter including center snap");
   #if JUCE_MAC && JUCE_ARM
    check (sha (levels) == "4ec514dc9e477fbfd0d9fea59a926564117e4f1bf593fbb8a6dcc52c13a0a959",
           "all 1,037 path level positions match the original converter on macOS ARM");
   #endif
    check (worstLevel < 2e-6, "path amplitude follows the full control curve within numerical precision");
    positions.clear();
    for (int n = 0; n <= 4096; ++n) positions.push_back (n / 4096.f);
    positions.insert (positions.end(), { -.5f, 1.25f, .8062000275f, .7047889829f, .474311769f });
    for (float center : { .5f, 64.f / 126.f })
        for (int offset = -2; offset <= 2; ++offset)
            positions.push_back (std::bit_cast<float> (std::bit_cast<std::int32_t> (center) + offset));
    levels.clear();
    worstLevel = 0;
    for (const auto position : positions)
    {
        const auto osc = amp::oscillatorLevelFromNormalized (position);
        append (levels, osc);
        append (levels, amp::masterLevelFromNormalized (position));
        const double u = std::clamp (position, 0.f, 1.f);
        const double scalar = u <= .5 ? u * 128 : 1 + 126 * u;
        worstLevel = std::max (worstLevel, std::abs (osc - .01 * std::pow (300., scalar / 127.)));
    }
   #if JUCE_MAC && JUCE_ARM
    check (sha (levels) == "69312b52382e80cd7631d216777ad18fb962d6c219cc057ca91f833fb4b6327a",
           "all 4,112 oscillator and master control pairs match the original converter on macOS ARM");
   #endif
    check (worstLevel < 4e-6 && amp::masterLevelFromNormalized (.5f) == .5f,
           "source amplitude and master center step match the captured control behavior");
    for (const float level : { 0.f, .01f, .125892348f, .413196f, 1.f, 2.f })
        for (const float pan : { 0.f, .092f, .25f, .5f, .743f, 1.f })
            for (const float env : { 0.f, .125f, .777f, 1.f })
                for (const auto [depth, enabled] : { std::pair { 0.f, true }, { .3f, true }, { 1.f, true }, { .7f, false } })
                    for (const float input : { 1.f, -1.f, .75f, -.125f, 0.f, .25f, -.625f })
                    {
                        const auto stereo = amp::apply (input, env, depth, amp::panGains (level, pan), enabled);
                        append (samples, stereo.left);
                        append (samples, stereo.right);
                    }
    check (sha (samples) == "d8fafd1af6921a043df1a6f7c5399b78397972af8ca70e29f26fdb40fa4a618b",
           "4,032 stereo amplifier samples match the original output including envelope depth and disabled state");
}

void measuredOscillatorNotes()
{
    // Frequencies from independent sustained notes in two eight-second reference WAV exports.
    constexpr std::array keys { 69, 57, 60, 61, 67, 81 };
    constexpr std::array rates { 48000, 44100 };
    constexpr std::array reference {
        std::array { 440.093942, 220.046971, 261.478181, 277.029277, 392.036727, 880.187778 },
        std::array { 440.192658, 220.096963, 261.537105, 277.090672, 392.124185, 880.385325 }
    };
    const auto patch = pureSine();
    for (size_t r = 0; r < rates.size(); ++r)
        for (size_t k = 0; k < keys.size(); ++k)
        {
            const int sr = rates[r];
            const auto wave = play (patch, { { 0, 0, keys[k], 127 } }, sr, 257, sr);
            const auto* samples = wave.getReadPointer (0);
            double first = 0, last = 0;
            int crossings = 0;
            for (int n = sr / 8; n < 7 * sr / 8; ++n)
                if (samples[n - 1] <= 0 && samples[n] > 0)
                {
                    last = n - 1 - static_cast<double> (samples[n - 1]) / (samples[n] - samples[n - 1]);
                    if (crossings++ == 0) first = last;
                }
            const auto measured = crossings > 1 ? sr * (crossings - 1) / (last - first) : 0.;
            check (std::abs (measured - reference[r][k]) < .002,
                   "oscillator key " + juce::String (keys[k]) + " at " + juce::String (sr)
                   + " Hz matches the original rendered note within 0.002 Hz");
        }
}
bool identical (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumSamples() != b.getNumSamples()) return false;
    for (int c = 0; c < 2; ++c) for (int n = 0; n < a.getNumSamples(); ++n) if (a.getSample (c, n) != b.getSample (c, n)) return false;
    return true;
}
double maxError (const juce::AudioBuffer<float>& a, const std::function<double (int, int)>& expected, int start, int end)
{
    double worst = 0;
    for (int c = 0; c < 2; ++c) for (int n = start; n < end; ++n) worst = std::max (worst, std::abs (a.getSample (c, n) - expected (c, n)));
    return worst;
}
double energy (const juce::AudioBuffer<float>& a, int start, int end)
{ double e = 0; for (int n = start; n < std::min (end, a.getNumSamples()); ++n) e += a.getSample (0, n) * (double) a.getSample (0, n); return e; }
double besselJ (int order, double x)
{
    double sum = 0, term = std::pow (x / 2, order) / std::tgamma (order + 1.0);
    for (int m = 0; m < 30; ++m) { sum += term; term *= -(x * x / 4) / ((m + 1.0) * (m + 1.0 + order)); }
    return sum;
}

void polyTests()
{
    const auto sine = play (pureSine(), { { 0, 0, 69, 127 } }, 24000);
    for (const auto& [key, value, expected] : std::vector<std::tuple<const char*, float, double>> { { "osc1Octave", 1, polyA5Hz }, { "osc1Semitone", 7, capturedHz (0x42918e8au) }, { "osc1Detune", 50, capturedHz (0x42d3e8d3u) } })
    {
        auto s = pureSine(); s.values[(size_t) effectParameterIndex (Kind::polySynth, key)] = value;
        const auto out = play (s, { { 0, 0, 69, 127 } }, 48000); // One second keeps 12.9 Hz neighbours resolvable.
        check (std::abs (windowedLevel (out, 0, expected, 0, 48000) - polySineLevel) < 2e-3 && windowedLevel (out, 0, polyA4Hz, 0, 48000) < .01, juce::String (key) + " moves the oscillator to the exact pitch");
    }
    const auto saw = play (with (Kind::polySynth, { { "sawModel", 0 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } }), { { 0, 0, 57, 127 } }, 48000);
    bool harmonics = true;
    for (int k = 1; k <= 6; ++k) harmonics = harmonics && std::abs (windowedLevel (saw, 0, polyA3Hz * k, 24000, 48000) / (.25 * 2 / (pi * k)) - 1) < .03;
    check (harmonics, "band-limited saw harmonics follow 2/(pi k)");
    const auto chord = play (pureSine(), { { 0, 0, 60, 127 }, { 0, 0, 64, 127 }, { 0, 0, 67, 127 } }, 4800);
    const auto c4 = play (pureSine(), { { 0, 0, 60, 127 } }, 4800);
    const auto e4 = play (pureSine(), { { 0, 0, 64, 127 } }, 4800);
    const auto g4 = play (pureSine(), { { 0, 0, 67, 127 } }, 4800);
    check (maxError (chord, [&] (int c, int n) { return c4.getSample (c, n) + e4.getSample (c, n) + g4.getSample (c, n); }, 0, 4800) < 5e-7,
           "polyphonic voices sum independently");
    {
        auto s = pureSine(); s.values[(size_t) effectParameterIndex (Kind::polySynth, "voiceMode")] = 2;
        InstrumentDSP dsp; dsp.prepare (rate, Kind::polySynth); dsp.configure (s);
        for (int n = 0; n < 9; ++n) dsp.noteOn (1, 60 + n, 1);
        check (dsp.activeVoices() == 8, "eight-voice mode steals rather than exceeding its limit");
    }
    const auto attack = with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 10 }, { "ampSustain", 1 }, { "ampRelease", 100 }, { "velocityAmp", 0 } });
    const auto shaped = play (attack, { { 0, 0, 69, 127 }, { 9600, 1, 69, 0 } }, 24000);
    const auto release = std::exp (-6.907755278982137 / (.1 * rate));
    check (maxError (shaped, [&] (int, int n)
    {
        const double level = n < 9600 ? std::min (1.0, (n + 1) / 480.0) : std::pow (release, n - 9600 + 1);
        return level * sine.getSample (0, n);
    }, 0, 16000) < 2e-6, "linear attack and -60 dB release follow their closed-form levels");
    check (shaped.getMagnitude (0, 9600 + 4800, 4800) < .25 * .0011, "release reaches -60 dB after its time");
    const auto filtered = play (with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 1 }, { "cutoffHz", 1000 }, { "resonance", 0 },
                                                         { "filterEnvelope", 0 }, { "keyTracking", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } }), { { 0, 0, 81, 127 } }, 48000);
    const auto omega = std::tan (pi * polyA5Hz / rate) / std::tan (pi * 1000 / rate);
    check (std::abs (windowedLevel (filtered, 0, polyA5Hz, 24000, 48000) - polySineLevel / std::abs (std::complex<double> (1 - omega * omega, 2 * omega))) < 1e-4, "voice filter matches the analytic state-variable response");
    const auto glide = play (with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 50 }, { "ampSustain", 1 }, { "velocityAmp", 0 },
                                                      { "voiceMode", 1 }, { "glideMs", 100 } }), { { 0, 0, 60, 127 }, { 24000, 0, 72, 127 } }, 96000);
    check (windowedLevel (glide, 0, capturedHz (0x42b79244u), 72000, 96000) > .96 * polySineLevel && windowedLevel (glide, 0, capturedHz (0x43379244u), 72000, 96000) < .01
           && glide.getMagnitude (0, 24000, 480) > .96 * polySineLevel, "legato glides to the new key without restarting its attack");
    const auto mono = play (with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 }, { "voiceMode", 0 } }),
                            { { 0, 0, 60, 127 }, { 4800, 0, 64, 127 }, { 24000, 1, 64, 0 } }, 48000);
    check (windowedLevel (mono, 0, capturedHz (0x4311aadeu), 4800, 24000) > .96 * polySineLevel && windowedLevel (mono, 0, capturedHz (0x43379244u), 28800, 48000) > .96 * polySineLevel, "mono mode returns to the earlier held key");
    const auto pedal = play (pureSine(), { { 0, 2, 64, 127 }, { 0, 0, 69, 127 }, { 4800, 1, 69, 0 }, { 24000, 2, 64, 0 } }, 48000);
    check (pedal.getMagnitude (0, 20000, 2400) > .96 * polySineLevel && pedal.getMagnitude (0, 40000, 2400) < 1e-4, "sustain pedal holds a released key until the pedal lifts");
    const auto bent = play (pureSine(), { { 0, 3, 16383, 0 }, { 0, 0, 69, 127 } }, 24000);
    check (std::abs (windowedLevel (bent, 0, capturedHz (0x42c26745u), 0, 24000) - polySineLevel) < 2e-3, "maximum wheel bends by the two-semitone default range");
    const auto tremolo = play (with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc2Level", 0 }, { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 },
                                                        { "lfoAmp", 1 }, { "lfoRateHz", 5 } }), { { 0, 0, 69, 127 } }, 9600);
    check (maxError (tremolo, [&] (int c, int n) { return sine.getSample (c, n) * (1 + std::sin (2 * pi * 5 * n / rate)) / 2; }, 0, 9600) < 3e-6, "LFO tremolo follows its closed form");
    const std::vector<Event> phrase { { 0, 0, 60, 100 }, { 700, 0, 64, 90 }, { 3000, 1, 60, 0 }, { 4100, 3, 12000, 0 }, { 6000, 1, 64, 0 } };
    auto legacyFilter = defaultEffectSettings (Kind::polySynth);
    legacyFilter.values[instruments::poly::filter24Model] = 0;
    check (identical (play (legacyFilter, phrase, 12000, 1), play (legacyFilter, phrase, 12000, 509)),
           "Standard filter rendering is independent of block size");
    auto capturedPatch = defaultEffectSettings (Kind::polySynth);
    capturedPatch.values[instruments::poly::ampContour] = 0;
    const auto perSample = play (capturedPatch, phrase, 12000, 1);
    const auto partitioned = play (capturedPatch, phrase, 12000, 509);
    const auto difference = maxError (perSample, [&] (int c, int n) { return partitioned.getSample (c, n); }, 0, 12000);
    // The four-pole source samples modulation at block subdivisions and rounds
    // grouped frames differently from scalar tails. The stock modulated phrase
    // peaks 8.89e-5 apart for these two partitions on the reference-tested kernel.
    check (difference < 1.0e-4, "the captured Filter 1 phrase stays within its measured partition error budget");
    check (identical (partitioned, play (capturedPatch, phrase, 12000, 509)),
           "Filter 1 modulation is reproducible with the same block schedule");
}

Settings unisonSine (Kind kind, int mode, int layers)
{
    auto s = pureSine (kind);
    s.values[(size_t) effectParameterIndex (kind, "voiceMode")] = static_cast<float> (mode);
    s.values[(size_t) effectParameterIndex (kind, "unison")] = static_cast<float> (layers - 1);
    s.values[(size_t) effectParameterIndex (kind, "unisonDetune")] = 37.5f;
    s.values[(size_t) effectParameterIndex (kind, "ampRelease")] = 30;
    return s;
}

void checkGroupLimit (const Settings& s, int expected, const juce::String& label)
{
    InstrumentDSP dsp;
    dsp.prepare (rate, s.kind);
    dsp.configure (s);
    for (int key = 0; key < expected + 2; ++key)
    {
        dsp.noteOn (1, 36 + key, 1);
        if (dsp.activeVoices() != std::min (key + 1, expected))
            throw std::runtime_error ((label + " allocated the wrong number of note groups at key " + juce::String (key + 1)).toStdString());
    }
    check (dsp.activeVoices() == expected, label + " plays at most " + juce::String (expected) + " simultaneous notes");
}

// Compare both channels to an independently summed sine chord. Linking each pitch to its pan
// makes the ordering observable even in the four-layer case, where exchanging layers would
// leave the mono spectrum unchanged. Stereo width and level are Halftrack's existing settings.
void checkLayerPitches (const Settings& s, std::initializer_list<int> pitchSteps, double width, const juce::String& label)
{
    const auto actual = play (s, { { 0, 0, 69, 127 } }, 9600);
    const int count = static_cast<int> (pitchSteps.size());
    juce::AudioBuffer<double> expected (2, actual.getNumSamples());
    expected.clear();
    int index = 0;
    for (const auto step : pitchSteps)
    {
        constexpr std::array periods { 0x42dee921u, 0x42da22a8u, 0x42d5773bu, 0x42d0e65cu };
        const double frequency = s.kind == Kind::polySynth ? capturedHz (periods.at (static_cast<size_t> (step + 1)))
                                                           : 440.0 * std::exp2 (step * 37.5 / 1200.0);
        const double pan = count == 1 ? 0 : width * (2.0 * index / (count - 1) - 1);
        for (int channel = 0; channel < 2; ++channel)
        {
            const auto gain = count == 1 ? .25 : .25 * std::sqrt ((1 + (channel == 0 ? -pan : pan)) / (2 * count));
            instruments::vco::SineSource source;
            instruments::vco::SourcePitchClock pitchClock;
            pitchClock.reset (std::bit_cast<float> (std::uint32_t { 0x43379244 }));
            for (int n = 0; n < expected.getNumSamples(); ++n)
            {
                const auto sample = s.kind == Kind::polySynth ? source.next (pitchClock.advance (std::bit_cast<float> (periods.at (static_cast<size_t> (step + 1)))))
                                                              : std::sin (2 * pi * frequency * n / rate);
                expected.addSample (channel, n, gain * sample);
            }
        }
        ++index;
    }
    const auto error = maxError (actual, [&] (int channel, int n) { return expected.getSample (channel, n); }, 0, actual.getNumSamples());
    check (error < 2e-5, label + " produces the specified layer pitches and stereo order");
}

void capturedUnisonTables()
{
    // Digests of the original ARM64 routines' outputs. Both sides serialize bytes in the
    // same order, so this compares every measured value independently of native byte order.
    juce::MemoryBlock layouts;
    for (int polyphony = 1; polyphony <= 32; ++polyphony)
    {
        for (int layers = 1; layers <= 32; ++layers)
        {
            const auto plan = instruments::planUnisonVoicing (static_cast<float> (polyphony), static_cast<float> (layers));
            const std::uint8_t pair[] { static_cast<std::uint8_t> (plan.noteGroups), static_cast<std::uint8_t> (plan.layers) };
            layouts.append (pair, sizeof (pair));
        }
    }
    check (juce::SHA256 (layouts).toHexString() == "8445d01430f864db3e0b3455cec382092c8e65ed32e91ddd88f45edbd058705c",
           "all 1,024 voice layouts match the captured allocator outputs");

    juce::MemoryBlock pitchFactors;
    for (int layers : { 1, 2, 4 })
    {
        for (int slot = 0; slot < 32; ++slot)
        {
            const int layer = slot / (32 / layers);
            const auto factor = static_cast<std::uint8_t> (instruments::unisonPitchFactor (layer));
            pitchFactors.append (&factor, sizeof (factor));
        }
    }
    check (juce::SHA256 (pitchFactors).toHexString() == "6ce61fdd91313162e8a1bb5b6b056ff108d99385ea6c629ebb19dbad07e64de9",
           "all 96 slot pitch coefficients match the captured outputs");
}

void unisonTests()
{
    capturedUnisonTables();
    for (int mode = 2; mode <= 4; ++mode)
    {
        const int pool = 8 << (mode - 2);
        for (int layers : { 1, 2, 4 })
            checkGroupLimit (unisonSine (Kind::polySynth, mode, layers), pool / layers,
                             juce::String (pool) + "-voice Poly Synth with " + juce::String (layers) + " layers");
    }
    for (int mode : { 0, 1 })
    {
        const auto s = unisonSine (Kind::polySynth, mode, 4);
        const juce::String label = mode == 0 ? "Mono" : "Legato";
        checkGroupLimit (s, 1, label);
        checkLayerPitches (s, { 0, 1, -1, 2 }, .7, label);
    }
    checkLayerPitches (unisonSine (Kind::polySynth, 3, 2), { 0, 1 }, .7, "two-layer Poly Synth");
    checkLayerPitches (unisonSine (Kind::polySynth, 3, 4), { 0, 1, -1, 2 }, .7, "four-layer Poly Synth");
    const auto three = unisonSine (Kind::polySynth, 2, 3);
    checkGroupLimit (three, 8, "Halftrack three-layer Poly Synth");
    checkLayerPitches (three, { -1, 0, 1 }, .7, "Halftrack three-layer Poly Synth");
    const auto table = unisonSine (Kind::wavetableSynth, 2, 2);
    checkGroupLimit (table, 8, "two-layer Wavetable");
    checkLayerPitches (table, { -1, 1 }, .5, "two-layer Wavetable");

    auto eight = unisonSine (Kind::polySynth, 2, 4);
    eight.values[instruments::poly::unisonDetune] = 0;
    // At zero detune all four layers of a key have the same fundamental.
    const auto chord = play (eight, { { 0, 0, 45, 127 }, { 4800, 0, 69, 127 }, { 24000, 0, 81, 127 } }, 48000);
    for (int channel = 0; channel < 2; ++channel)
        check (windowedLevel (chord, channel, polyA2Hz, 9600, 24000) > .1 && windowedLevel (chord, channel, polyA4Hz, 9600, 24000) > .1
               && windowedLevel (chord, channel, polyA2Hz, 24000, 48000) < 1e-5 && windowedLevel (chord, channel, polyA4Hz, 24000, 48000) > .1
               && windowedLevel (chord, channel, polyA5Hz, 24000, 48000) > .1, "third key steals the oldest four-layer note on channel " + juce::String (channel + 1));
}

// The reference fixture captures which slot is selected and whether it enters the
// previous-note release path. MIDI channel 1 in Halftrack corresponds to native channel 0.
void smartSlotMeasurements()
{
    using instruments::SmartVoiceSlot;
    std::array<SmartVoiceSlot, 32> slots {};
    juce::MemoryBlock choices, releaseFlags;
    const auto capture = [&] (int count)
    {
        const auto activeRange = std::span (slots).first (static_cast<size_t> (count));
        const int index = instruments::selectSmartVoice (activeRange, 1, 60);
        if (index < 0 || index >= count) throw std::runtime_error ("Smart selector returned an invalid slot");
        const auto& selected = activeRange[static_cast<size_t> (index)];
        const auto choice = static_cast<std::uint8_t> (index);
        const auto release = static_cast<std::uint8_t> (selected.held || selected.sustained);
        choices.append (&choice, 1);
        releaseFlags.append (&release, 1);
    };
    const auto makeSlot = [] (int activity, std::uint32_t serial, int match)
    {
        SmartVoiceSlot slot;
        slot.held = (activity & 1) != 0;
        slot.sustained = (activity & 2) != 0;
        slot.serial = serial;
        slot.note = (match & 1) != 0 ? 60 : 61;
        slot.channel = (match & 2) != 0 ? 1 : 2;
        return slot;
    };
    // Both activity bits and both identity fields vary independently in each of two slots.
    // Serial pairs test ties, both orderings and both unsigned integer boundaries.
    constexpr std::array<std::array<std::uint32_t, 2>, 5> serials {{
        { 0, 0 }, { 1, 2 }, { 2, 1 }, { 0x7fffffff, 0x80000000 }, { 0xffffffff, 0 }
    }};
    for (int activity = 0; activity < 16; ++activity)
        for (int match = 0; match < 16; ++match)
            for (const auto& serial : serials)
            {
                slots[0] = makeSlot (activity, serial[0], match);
                slots[1] = makeSlot (activity >> 2, serial[1], match >> 2);
                capture (2);
            }

    // Make each position in every supported pool the sole exact match, sole free slot,
    // and oldest occupied slot. The cursor and envelope level have no role in this mode.
    for (int count = 1; count <= 32; ++count)
        for (int position = 0; position < count; ++position)
        {
            const auto pivot = static_cast<size_t> (position);
            for (int i = 0; i < count; ++i) slots[static_cast<size_t> (i)] = makeSlot (1 + i % 2, static_cast<std::uint32_t> (count - i), 1);
            slots[pivot] = makeSlot (1, static_cast<std::uint32_t> (count), 3);
            capture (count);
            for (int i = 0; i < count; ++i) slots[static_cast<size_t> (i)] = makeSlot (1 + i % 2, static_cast<std::uint32_t> (i), 2);
            slots[pivot] = makeSlot (0, 0xffffffff, 1);
            capture (count);
            for (int i = 0; i < count; ++i) slots[static_cast<size_t> (i)] = makeSlot (1 + i % 2, 0xfffffffe, 1);
            slots[pivot] = makeSlot (1, 0, 2);
            capture (count);
        }
    check (choices.getSize() == 2864
           && juce::SHA256 (choices).toHexString() == "bc60939f1b5a82b0da674bfa1eccdda7b598a47c73590dadeaccc6e51d4569df",
           "all measured Smart slot choices agree with the original instructions");
    check (juce::SHA256 (releaseFlags).toHexString() == "bc80454c29f535b08c05e36af249d6bb1fa31261cb7a1169445ca9d2fa288ce3",
           "every measured previous-note release condition agrees with the original instructions");
}

// The captured fixtures specify the integer input of each frame so the random
// generator and its seed are independent of the conversion and filter under test.
void capturedNoiseSamples()
{
    constexpr std::array rates { 8000, 44100, 48000, 96000, 192000 };
    constexpr std::array colors { 20.0f, 100.0f, 1000.0f, 3819.71875f, 7639.4375f, 16000.0f, 22000.0f };
    std::array<std::uint32_t, 512> inputs { 0, 0x7fffffff, 0x40000000, 1, 0x7ffffffe,
                                            0x3fffffff, 0x40000001, 0x20000000, 0x60000000 };
    std::uint32_t seed = 0x3579ad;
    for (size_t i = 9; i < inputs.size(); ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        inputs[i] = seed >> 1;
    }
    juce::MemoryBlock coefficientBytes, sampleBytes;
    const auto appendFloat = [] (juce::MemoryBlock& output, float value)
    {
        const auto word = std::bit_cast<std::uint32_t> (value);
        for (int shift : { 0, 8, 16, 24 })
        {
            const auto byte = static_cast<std::uint8_t> (word >> shift);
            output.append (&byte, sizeof (byte));
        }
    };
    noise::Source source;
    for (int sampleRate : rates)
        for (float color : colors)
        {
            const auto coefficients = noise::Coefficients::from (sampleRate, color);
            appendFloat (coefficientBytes, coefficients.feedforward);
            appendFloat (coefficientBytes, coefficients.feedback);
            source.reset();
            for (auto input : inputs) appendFloat (sampleBytes, source.next (input, coefficients));
        }
    check (juce::SHA256 (coefficientBytes).toHexString() == "503f16d98f3235e12fe1298a0e1eba9a8b485827a40e8f55f1fea867c137c9f1",
           "35 noise filter coefficient pairs match the bits captured from the original program");
    check (juce::SHA256 (sampleBytes).toHexString() == "5cc7b05bbd7dc3f0e5139fc8fc20d1d129f87b3819838d7cba5885b63549e8b1",
           "17,920 noise samples match the original filter and integer conversion bit for bit");
}

void polyNoisePlayback()
{
    auto patch = with (Kind::polySynth, { { "osc1Level", 0 }, { "osc2Level", 0 }, { "filterType", 0 },
                                         { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 },
                                         { "noiseLevel", 1 }, { "noiseColorHz", 22000 } });
    constexpr int length = 2048;
    const std::vector<Event> note { { 0, 0, 69, 127 } };
    const auto white = play (patch, note, length);
    const auto color = static_cast<size_t> (effectParameterIndex (Kind::polySynth, "noiseColorHz"));
    const auto level = static_cast<size_t> (effectParameterIndex (Kind::polySynth, "noiseLevel"));
    patch.values[color] = 100;
    const auto dark = play (patch, note, length);
    patch.values[level] = .5f;
    const auto half = play (patch, note, length);
    patch.values[level] = 0;
    const auto silent = play (patch, note, length);

    // At 48 kHz the measured 22 kHz setting passes the incoming noise. Use that
    // render as input to an independent check of the measured 100 Hz coefficients.
    constexpr float feed = std::bit_cast<float> (std::uint32_t { 0x3c567750 });
    constexpr float feedback = std::bit_cast<float> (std::uint32_t { 0xbf7ca623 });
    for (int channel = 0; channel < 2; ++channel)
    {
        double history = 0, colorError = 0;
        bool halfLevel = true;
        for (int i = 0; i < length; ++i)
        {
            history = feed * static_cast<double> (white.getSample (channel, i)) - feedback * history;
            colorError = std::max (colorError, std::abs (dark.getSample (channel, i) - history));
            halfLevel = halfLevel && half.getSample (channel, i) == .5f * dark.getSample (channel, i);
        }
        check (white.getMagnitude (channel, 0, length) > .1f && colorError < 2e-6,
               "Poly Synth Noise Color filters the audible noise with the measured 100 Hz response");
        check (halfLevel && silent.getMagnitude (channel, 0, length) == 0,
               "Poly Synth Noise level halves the colored signal and silences it at zero");
    }
}

void capturedNoiseColorSteps()
{
    std::vector<std::uint32_t> words;
    words.reserve (24 * 4200 * 5);
    const auto append = [&] (std::uint32_t word) { words.push_back (juce::ByteOrder::swapIfBigEndian (word)); };
    for (int sampleRate : { 44100, 48000, 96000 })
        for (const auto& [start, target] : { std::pair { 20.f, 1000.f }, std::pair { 22000.f, 20.f } })
            for (int initial : { 0, 1, 37, 100 })
            {
                noise::ColorRamp ramp;
                noise::Source source;
                ramp.reset (sampleRate, start);
                // Each enabled frame advances the clock even at a steady cutoff.
                for (int i = 0; initial != 0 && i < 101 - initial; ++i) ramp.advance (sampleRate);
                ramp.setTarget (target);
                for (std::uint32_t frame = 0; frame < 4200; ++frame)
                {
                    const auto c = ramp.advance (sampleRate);
                    const auto sample = source.next ((frame * 4132427u + 991u) & 0x7fffffffu, c);
                    append (std::bit_cast<std::uint32_t> (ramp.currentHz()));
                    append (std::bit_cast<std::uint32_t> (c.feedforward));
                    append (static_cast<std::uint32_t> (ramp.countdown()));
                    append (static_cast<std::uint32_t> (ramp.remainingSteps()));
                    append (std::bit_cast<std::uint32_t> (sample));
                }
            }
    check (juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString()
               == "621fad448daa52a13c8bf84bf0a40bef9ae5c6c6ec0f4cd46881aae775fc2a2e",
           "noise color state and PCM match all 100,800 captured frames across rising and falling edits");
}

void polyNoiseColorEdits()
{
    struct Edit { int frame; float cutoff; bool enabled, retrigger; };
    constexpr std::array edits { Edit { 0, 100, true, false }, Edit { 137, 6000, true, false },
                                 Edit { 213, 6000, true, false }, Edit { 601, 6000, true, true },
                                 Edit { 1237, 600, true, false }, Edit { 1391, 600, true, false },
                                 Edit { 1700, 600, false, false }, Edit { 1937, 600, true, false } };
    constexpr int frames = 6400;
    const auto render = [&] (bool colored, std::span<const int> blocks)
    {
        auto patch = with (Kind::polySynth, { { "osc1Level", 0 }, { "osc2Level", 0 }, { "filterType", 0 },
                                             { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 },
                                             { "noiseLevel", 1 }, { "noiseColorHz", colored ? edits.front().cutoff : 22000.f } });
        const auto cutoff = static_cast<size_t> (effectParameterIndex (Kind::polySynth, "noiseColorHz"));
        const auto level = static_cast<size_t> (effectParameterIndex (Kind::polySynth, "noiseLevel"));
        InstrumentDSP dsp;
        dsp.prepare (rate, patch.kind);
        juce::AudioBuffer<float> out (2, frames);
        out.clear();
        size_t block = 0;
        for (size_t i = 0; i < edits.size(); ++i)
        {
            const auto& edit = edits[i];
            patch.values[cutoff] = colored ? edit.cutoff : 22000.f;
            patch.values[level] = edit.enabled ? 1.f : 0.f;
            dsp.configure (patch);
            if (i == 0 || edit.retrigger) dsp.noteOn (1, 69, 1);
            const int end = i + 1 < edits.size() ? edits[i + 1].frame : frames;
            for (int at = edit.frame; at < end;)
            {
                const int count = std::min (end - at, blocks[block++ % blocks.size()]);
                dsp.render (out.getWritePointer (0, at), out.getWritePointer (1, at), count);
                at += count;
            }
        }
        return out;
    };
    constexpr std::array contiguous { frames };
    constexpr std::array irregular { 1, 37, 100, 17, 509, 2, 101 };
    const auto white = render (false, contiguous);
    const auto colored = render (true, contiguous);
    check (identical (colored, render (true, irregular)), "noise color edits are independent of render partition");

    float hz = edits.front().cutoff, target = hz, delta = 0;
    int enabledFrames = 0, steps = 0;
    double history = 0, error = 0;
    for (size_t i = 0; i < edits.size(); ++i)
    {
        const auto& edit = edits[i];
        if (target != edit.cutoff)
        {
            target = edit.cutoff;
            delta = (target - hz) / 40.f;
            steps = 40;
        }
        const int end = i + 1 < edits.size() ? edits[i + 1].frame : frames;
        for (int frame = edit.frame; frame < end; ++frame)
        {
            if (edit.enabled)
            {
                if (enabledFrames++ % 101 == 0 && steps > 0) hz = --steps == 0 ? target : hz + delta;
                const auto a = std::min (1.f, (static_cast<float> (2 * pi) * hz) / static_cast<float> (rate));
                history = a * static_cast<double> (white.getSample (0, frame)) - (a - 1.f) * history;
            }
            for (int channel = 0; channel < 2; ++channel)
                error = std::max (error, std::abs (colored.getSample (channel, frame) - (edit.enabled ? history : 0.)));
        }
    }
    check (white.getMagnitude (0, 0, frames) > .1f && error < 2e-6,
           "audible cutoff ramps retain their clock and history across re-targets, repeated values, retrigger, and disabling");
}

std::vector<float> noiseColorPositions()
{
    std::vector<float> positions { -1.f, -.01f };
    for (int i = 0; i <= 1024; ++i) positions.push_back (i / 1024.f);
    positions.insert (positions.end(), { 1.01f, 2.f, std::nextafter (.5f, 0.f), std::nextafter (.5f, 1.f) });
    return positions;
}

void normalizedNoiseColor()
{
    const auto field = effectParameterIndex (Kind::polySynth, "noiseColorHz");
    const auto positions = noiseColorPositions();
    check (positions.size() == testdata::noiseColorHzBits.size(), "normalized noise color fixture is complete");
    std::uint32_t worstUlps = 0;
    float worstPosition = 0;
    for (size_t i = 0; i < positions.size(); ++i)
    {
        const auto normalized = positions[i];
        const auto hz = effectProportionToValue (Kind::polySynth, field, normalized);
        // At maximum, the original cutoff lies one float above the public 22 kHz limit.
        const auto expected = std::min (std::bit_cast<std::uint32_t> (22000.f), testdata::noiseColorHzBits[i]);
        const auto actual = std::bit_cast<std::uint32_t> (hz);
        worstUlps = std::max (worstUlps, std::max (expected, actual) - std::min (expected, actual));
        const auto back = effectValueToProportion (Kind::polySynth, field, hz);
        worstPosition = std::max (worstPosition, std::abs (std::clamp (normalized, 0.f, 1.f) - back));
    }
    // The capture used the ARM macOS implementation of expf.
   #if JUCE_MAC && JUCE_ARM
    check (worstUlps == 0, "all 1,031 normalized Noise Color positions match captured float frequencies");
   #else
    check (worstUlps <= 3, "all 1,031 normalized Noise Color positions match within three float steps");
   #endif
    check (worstPosition < 2e-6f, "physical frequencies round-trip across the full Noise Color control");
}

void writeProjectWithoutControl (const juce::File& file, const juce::File& legacy, const juce::String& property)
{
    auto xml = juce::XmlDocument::parse (file);
    check (xml && xml->getChildByName ("EDIT"), "read saved XML for missing " + property + " fixture");
    int removed = 0;
    for (auto* track : xml->getChildByName ("EDIT")->getChildWithTagNameIterator ("TRACK"))
        for (auto* device : track->getChildWithTagNameIterator ("PLUGIN"))
            if (device->hasAttribute (property)) { device->removeAttribute (property); ++removed; }
    check (removed == 1 && xml->writeTo (legacy), "write legacy project without " + property);
}

void capturedFilter24()
{
    using namespace instruments::filter24;
    const auto input = [] (std::uint32_t i)
    {
        if (i == 0) return 1.0f;
        auto x = i * 1664525u + 1013904223u;
        x = (x ^ (x >> 16)) * 2246822519u;
        return static_cast<float> (static_cast<int> (x >> 16) - 32768) / 16384.0f;
    };
    const auto capture = [&] (LowPass& filter, const Coefficients& coefficients, std::vector<std::uint32_t>& words)
    {
        unsigned position = 0;
        for (int frames : { 1, 7, 8, 9, 16, 31, 64, 45 })
            for (int i = 0; i < frames; ++i)
                words.push_back (std::bit_cast<std::uint32_t> (filter.next (input (position++), coefficients, arithmeticForFrame (i, frames))));
    };
    std::vector<std::uint32_t> words;
    bool coefficientsMatch = true;
    for (const auto& item : testdata::filter24References)
    {
        const auto c = Coefficients::from (item.sampleRate, item.cutoff, item.q);
        const std::array actual { c.a, c.b, c.d, c.inputLow, c.inputBand };
        std::array<float, 5> original {};
        for (size_t i = 0; i < original.size(); ++i)
        {
            original[i] = std::bit_cast<float> (item.coefficients[i]);
            coefficientsMatch = coefficientsMatch && std::abs (actual[i] - original[i]) < 5e-7f;
        }
        LowPass filter;
        capture (filter, { original[0], original[1], original[2], original[3], original[4] }, words);
    }
    check (coefficientsMatch && words.size() == 1629
               && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
                   == "f9f453b4e8014075180a5b71efa5ea6ec93bf6c2ee4e4cacce3446d1552a005d",
           "the filter matches nine captured coefficient sets and 1,629 exact original output samples across block shapes");
   #if JUCE_MAC && JUCE_ARM
    words.clear();
    for (float sr : { 8000.f, 32000.f, 44100.f, 48000.f, 96000.f, 192000.f })
        for (float cutoff : { 30.f, 200.f, 1000.f, 4192.75f, 20000.f, 22000.f })
            for (float q : { .1f, .70710677f, 1.f, 2.7f, 19.5f, 120.f })
            {
                LowPass filter;
                capture (filter, Coefficients::from (sr, cutoff, q), words);
            }
    check (words.size() == 39096 && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
               == "0df22efd5e9bca2d78a21ba0029da47c748b12182b9891390679f4f2ade7d61a",
           "the Mac coefficient calculation and both filter sections match all 39,096 original samples");

    words.clear();
    for (float sr : { 8000.f, 32000.f, 44100.f, 48000.f, 96000.f, 192000.f })
    {
        LowPass filter;
        const auto coefficients = Coefficients::from (sr, 833.7823486f, 3.5621593f);
        unsigned sample = 0;
        for (int frames : { 1, 7, 8, 9, 16, 24, 31, 44, 45, 48, 64, 113, 128, 255, 256, 398, 511, 512, 1024 })
        {
            const int width = controlBlockWidth (frames, sr);
            for (int start = 0; start < frames; start += width)
            {
                const int length = std::min (width, frames - start);
                for (int i = 0; i < length; ++i)
                    words.push_back (std::bit_cast<std::uint32_t> (
                        filter.next (input (sample++), coefficients, arithmeticForFrame (i, length))));
            }
        }
    }
    check (words.size() == 20964 && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
               == "d4e07445a95934753e5a80e1fefc44690903c43909f2da6786b53660c1eebc62",
           "20,964 samples match the complete filter graph across 19 block sizes and six sample rates");
   #endif
    namespace poly = instruments::poly;
    auto patch = pureSine();
    patch.values[poly::ampPathMode] = 1;
    patch.values[poly::filterEnvelope] = patch.values[poly::velocityCutoff] = patch.values[poly::keyTracking] = 0;
    const auto dry = play (patch, { { 0, 0, 69, 127 } }, 96000, 113);
    patch.values[poly::filterType] = 2;
    patch.values[poly::filter24Model] = 1;
    const auto harmonic = [] (const juce::AudioBuffer<float>& signal, int multiple)
    {
        std::complex<double> sum;
        for (int i = 48000; i < 96000; ++i)
        {
            const double w = .5 - .5 * std::cos (2 * pi * (i - 48000) / 47999.);
            sum += w * signal.getSample (0, i) * std::polar (1., -2 * pi * polyA4Hz * multiple * i / rate);
        }
        return sum;
    };
    struct Take { float cutoff, q; std::array<double, 3> gain, phase; };
    constexpr Take takes[] {
        { 22000, .1f, { -.00099984, -.00400646, -.01613043 }, { -1.374487, -2.750989, -5.518331 } },
        { 833.7823486f, .1f, { -10.37825389, -20.95311098, -35.12645166 }, { -133.199173, 176.065950, 124.992279 } },
        { 833.7823486f, 3.5621593f, { 4.45015924, 9.73388060, -22.56098578 }, { -42.330563, 156.831896, 35.675035 } }
    };
    bool transferMatches = true;
    constexpr std::array multiples { 1, 2, 4 };
    for (const auto& take : takes)
    {
        patch.values[poly::filter1CutoffHz] = take.cutoff;
        patch.values[poly::filter1Q] = take.q;
        const auto wet = play (patch, { { 0, 0, 69, 127 } }, 96000, 113);
        for (size_t i = 0; i < multiples.size(); ++i)
        {
            const auto ratio = harmonic (wet, multiples[i]) / harmonic (dry, multiples[i]);
            transferMatches = transferMatches && std::abs (20 * std::log10 (std::abs (ratio)) - take.gain[i]) < .006
                              && std::abs (std::remainder (std::arg (ratio) * 180 / pi - take.phase[i], 360.)) < .04;
        }
    }
    check (transferMatches, "the rendered Poly Synth filter gain and phase agree with the original filtered and bypassed notes");
}

void capturedSaw()
{
    using namespace instruments::vco;
    const auto& table = sawImpulseTable();
    check (juce::SHA256 (table.data(), sizeof (table)).toHexString()
               == "b41c45adde032f3aed36c55ff63f1a7a3712c79eb463fd8c29323f293dd2250b",
           "all 833 generated saw impulse coefficients match the captured constructor");
    struct Capture { std::uint32_t base; const char* expected; };
    constexpr Capture cases[] {
        { 0x42f4b617u, "36cda92a698cd73b52e1d45b242a1a2c35f9fcb5b6e3be72fc408136916a275f" },
        { 0x43289e45u, "1b66eda1f6e34aef93e9deff2df667f4fe8360fd94f7d4c4685f754dc84d288c" },
        { 0x43379244u, "8f9b5b53afaee9353fb834bdd8cc6489a84d7d615b00a403170611159c8847de" },
        { 0x43b79244u, "9c8b4540fcd94e5f4a7a23c1d650b28090f8db306c31de265b98cb11c2548c45" }
    };
    constexpr std::pair<float, float> keys[] { { 8, 8 }, { -7, -7 }, { .75f, .75f }, { 0, 0 },
                                              { 4.75f, 4.75f }, { -4, -4 }, { 0, .75f }, { 3.25f, -.5f } };
    for (auto capture : cases)
    {
        const float base = std::bit_cast<float> (capture.base);
        std::vector<std::uint32_t> words;
        for (auto [first, second] : keys)
        {
            SourcePitchClock clock;
            clock.reset (base);
            OscillatorEdges edges;
            SawSource saw;
            saw.select (base, edges);
            for (int i = 0; i < 2048; ++i)
            {
                const float target = std::max (4.0f, period (base, ratio (i < 777 ? first : second)));
                words.push_back (std::bit_cast<std::uint32_t> (saw.next (clock.advance (target), edges, table)));
            }
        }
        check (juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString() == capture.expected,
               "saw impulses, leakage, frequency ceiling and pitch transitions match the original sample stream");
    }
    for (int source = 0; source < 2; ++source)
    {
        const auto patch = with (Kind::polySynth, { { "sawModel", 1 }, { "osc1Shape", 0 }, { "osc2Shape", 0 },
            { "osc1Level", source == 0 ? 1.f : 0.f }, { "osc2Level", source == 1 ? 1.f : 0.f }, { "osc2Detune", 0 },
            { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } });
        const auto signal = play (patch, { { 0, 0, 69, 127 } }, 2048, 113);
        const juce::String expected = "ee7487672791b950d330cf3f15f119691250198121462412ed562dc40fb80fab";
        check (juce::SHA256 (signal.getReadPointer (0), 2048 * sizeof (float)).toHexString() == expected
               && juce::SHA256 (signal.getReadPointer (1), 2048 * sizeof (float)).toHexString() == expected,
               "normal MIDI playback reaches the measured saw on oscillator " + juce::String (source + 1));
    }
}

void capturedPulse()
{
    using namespace instruments::vco;
    std::vector<std::uint32_t> words;
    const auto digest = [&] { return juce::SHA256 (words.data(), words.size() * sizeof (words.front())).toHexString(); };
    for (int i = 0; i <= 1024; ++i) words.push_back (std::bit_cast<std::uint32_t> (pulseDuty (i / 1024.0f)));
    for (int delta : { -2, -1, 1, 2 })
        words.push_back (std::bit_cast<std::uint32_t> (pulseDuty (std::bit_cast<float> (0x3f000000u + delta))));
    check (digest() == "c63e9843323b5effe943bac8113b77b7a09fdf59e7c9989e6adeb5dc7a019e99",
           "1,029 native pulse width positions match the measured duty factors");
    struct Sequence { float startWidth, endWidth, startKey, endKey; };
    constexpr Sequence sequences[] {
        { .25f, .25f, .75f, .75f }, { .5f, .5f, .75f, .75f }, { .75f, .75f, .75f, .75f },
        { 0, 0, 0, 0 }, { 1, 1, -3, -3 }, { .27f, .27f, 3, -1 }, { .15f, .83f, .75f, .75f },
        { .91f, .04f, 1, 4.75f }, { .03f, 1, 6.5f, 7.5f }
    };
    struct Capture { std::uint32_t base; const char* hash; };
    constexpr Capture cases[] {
        { 0x42f4b617u, "7332fc927cbe670bb2d71d13d579668374795964dfaac6fa1c670b70c7418d7a" },
        { 0x43289e45u, "35a964ed2be8d5fe2fb72c23520bd1bee06661bb10bd2d200ec32f76f3e0e371" },
        { 0x43379244u, "9ca6932b938a62791f5b0c412b78473e44dc1fe05fc85c58b9fc7599382c0785" },
        { 0x43b79244u, "c7be3d01edf05cd79f472459d3024eaef515b4ecbc27ae1e9ebc906d3dddf50f" }
    };
    const auto& table = sawImpulseTable();
    for (auto capture : cases)
    {
        words.clear();
        const auto base = std::bit_cast<float> (capture.base);
        for (const auto& sequence : sequences)
        {
            SourcePitchClock pitch;
            OscillatorEdges edges;
            PulseSource source;
            pitch.reset (base);
            source.select (base, pulseDuty (sequence.startWidth), edges);
            for (int frame = 0; frame < 2048; ++frame)
            {
                if (frame == 777) source.setDuty (pulseDuty (sequence.endWidth));
                const float key = frame < 777 ? sequence.startKey : sequence.endKey;
                const float target = std::max (4.0f, period (base, ratio (key)));
                const bool due = pitch.controlDue();
                words.push_back (std::bit_cast<std::uint32_t> (source.next (pitch.advance (target), target, due, edges, table)));
            }
        }
        check (digest() == capture.hash, "pulse edges, control latching, high pitch limiting and width glides match original samples");
    }
    {
        words.clear();
        const auto base = std::bit_cast<float> (0x43379244u);
        SourcePitchClock pitch;
        OscillatorEdges edges;
        PulseSource source;
        pitch.reset (base);
        source.select (base, pulseDuty (.1f), edges);
        const auto target = period (base, ratio (.75f));
        for (int frame = 0; frame < 9660; ++frame)
        {
            if (frame == 41 || frame == 174) source.setDuty (pulseDuty (.9f));
            if (frame == 900) source.setDuty (pulseDuty (.03f));
            if (frame == 5500) source.setDuty (pulseDuty (1.0f));
            const bool due = pitch.controlDue();
            words.push_back (std::bit_cast<std::uint32_t> (source.next (pitch.advance (target), target, due, edges, table)));
        }
        check (digest() == "58758f2485baef874ede4341cb25b2c4ae2cd309552c7902c3ff9b613d09c3a7",
               "pulse width notifications can repeat, reverse mid-ramp and reach both final targets");
    }
    for (int oscillator = 0; oscillator < 2; ++oscillator)
    {
        const auto patch = with (Kind::polySynth, { { "pulseModel", 1 }, { "osc1Shape", 1 }, { "osc2Shape", 1 },
            { "osc1PulsePosition", .25f }, { "osc2PulsePosition", .75f }, { "osc2Detune", 0 },
            { "osc1Level", oscillator == 0 ? 1.f : 0.f }, { "osc2Level", oscillator == 1 ? 1.f : 0.f },
            { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 } });
        const auto signal = play (patch, { { 0, 0, 69, 127 } }, 2048, 113);
        const char* expected = oscillator == 0 ? "9bf00598b83d800c2f286c71a783f9218cd97be72e9a45f44b1a9f1f8adcbe7e"
                                               : "2ed75cb7eb9cf4593df6f1d58a41de0bf110ac7293be1246fa02892782d47bc6";
        check (juce::SHA256 (signal.getReadPointer (0), 2048 * sizeof (float)).toHexString() == expected
               && juce::SHA256 (signal.getReadPointer (1), 2048 * sizeof (float)).toHexString() == expected,
               "both MIDI oscillator slots play independent measured pulse widths");
    }
}

void capturedSubOscillators()
{
    using namespace instruments::vco;
    struct Level { float position; std::uint32_t bits; };
    constexpr Level minimum { 0, 0x3c23d70a }, half { .5f, 0x3dd08c09 }, full { 1, 0x3f800001 };
    constexpr Level low { .05f, 0x3c4ea2fb };
    struct Move { Level start, end; float key, endKey; };
    constexpr Move moves[] { { half, half, .75f, .75f }, { full, full, .75f, .75f }, { low, low, 0, 0 },
        { { .4f, 0x3d831ba5 }, { .95f, 0x3f4bb790 }, .75f, .75f }, { full, minimum, 1.2f, .75f },
        { minimum, half, -.5f, 1.5f }, { { .91f, 0x3f29b0bd }, { .22f, 0x3ce36efd }, 5.25f, 6 } };
    for (const auto& move : moves)
        for (auto level : { move.start, move.end })
            check (std::abs (subLevel (level.position) - std::bit_cast<float> (level.bits)) < 3e-7f, "sub level matches the original physical gain");
   #if JUCE_MAC && defined (__aarch64__)
    std::vector<float> levels;
    for (int i = 0; i <= 1024; ++i) levels.push_back (subLevel (i / 1024.0f));
    for (int d : { -2, -1, 1, 2 }) levels.push_back (subLevel (std::bit_cast<float> (0x3f000000u + d)));
    for (int i = 0; i < 10; ++i) levels.push_back (subLevel (static_cast<float> (i * 1.0e-8)));
    check (juce::SHA256 (levels.data(), levels.size() * sizeof (float)).toHexString()
           == "0b594f3ead33cf4f5841ed097844c3bfc02299a8f93b9e2e866c8b11d92460f8", "all 1,039 sub-level positions match the ARM64 capture");
   #endif
    std::vector<float> samples;
    const auto& table = sawImpulseTable();
    for (auto baseWord : { 0x42f4b617u, 0x43289e45u, 0x43379244u, 0x43b79244u })
        for (int shape = 0; shape < 3; ++shape)
            for (const auto& move : moves)
            {
                const float base = std::bit_cast<float> (baseWord);
                SourcePitchClock pitch; pitch.reset (base);
                SineSource sine; SawSource saw; PulseSource pulse; OscillatorEdges edges;
                if (shape == 1) saw.select (base, edges);
                if (shape == 2) pulse.select (base, pulseDuty (.5f), edges, std::bit_cast<float> (move.start.bits));
                for (int frame = 0; frame < 1536; ++frame)
                {
                    const auto level = std::bit_cast<float> (frame < 545 ? move.start.bits : move.end.bits);
                    const float desired = period (base, ratio (frame < 545 ? move.key : move.endKey));
                    const float target = shape == 0 ? desired : std::max (4.0f, desired);
                    const bool due = pitch.controlDue(); const auto current = pitch.advance (target);
                    switch (shape)
                    {
                        case 0: samples.push_back (sine.next (current, level)); break;
                        case 1: samples.push_back (saw.next (current, edges, table, level)); break;
                        case 2: samples.push_back (pulse.next (current, target, due, edges, table, level)); break;
                    }
                }
            }
    check (juce::SHA256 (samples.data(), samples.size() * sizeof (float)).toHexString()
           == "4cead651bff5775b2d255a4a19b82393fa8dfcff09594111ea4f30bc6f8a97c2", "129,024 samples match the original sub-oscillator through level edits and pitch changes");
    for (int slot = 0; slot < 2; ++slot)
    {
        auto patch = pureSine();
        using namespace instruments::poly;
        patch.values[osc1Level] = slot == 0 ? 1 : 0; patch.values[osc2Level] = slot == 1 ? 1 : 0;
        patch.values[osc2Shape] = 3; patch.values[osc2Detune] = 0;
        patch.values[slot == 0 ? osc1SubLevel : osc2SubLevel] = 1;
        const auto audio = play (patch, { { 0, 0, 69, 127 } }, 48000, 113);
        const auto main = windowedLevel (audio, 0, polyA4Hz, 12000, 36000);
        const auto sub = windowedLevel (audio, 0, polyA4Hz / 2, 12000, 36000);
        check (std::abs (sub - polySineLevel) < 1e-4 && main > .98 * polySineLevel && main < 1.02 * polySineLevel,
               "oscillator " + juce::String (slot + 1) + " plays its full-level octave below A4 (" + juce::String (sub, 6) + ", carrier " + juce::String (main, 6) + ")");
    }
}

void pulseProject (const juce::File& directory)
{
    namespace poly = instruments::poly;
    Session session (false);
    ok (session.addMidiTrack ("Pulse"), "add pulse track");
    const auto track = session.snapshot().tracks.back().id;
    ok (session.setTrackInstrument (track, Kind::polySynth), "create pulse model");
    const auto info = [&] { return session.snapshot().tracks.back().instrument; };
    auto patch = info().effect;
    check (patch.values[poly::pulseModel] == 1 && patch.values[poly::osc1PulsePosition] == .5f
           && patch.values[poly::osc2PulsePosition] == .5f, "fresh pulse controls select the measured position law");
    patch.values[poly::osc1Shape] = 1;
    patch.values[poly::osc1Width] = .24f;
    patch.values[poly::osc1PulsePosition] = .76f;
    ok (session.setNativeEffectSettings (info().id, patch), "change historic and native pulse widths independently");
    ok (session.setDeviceAutomation (info().id, poly::osc1Width, { false, { { 0, .12f }, { 1, .82f } } }),
        "store a classic width automation lane");
    ok (session.setDeviceAutomation (info().id, poly::osc1PulsePosition, { false, { { 0, .76f }, { 1, .31f } } }),
        "store a position automation lane");
    patch.values[poly::osc1SubLevel] = .3f; patch.values[poly::osc2SubLevel] = .8f;
    ok (session.setNativeEffectSettings (info().id, patch), "set independent sub levels");
    session.undo(); check (info().effect.values[poly::osc1SubLevel] == 0 && info().effect.values[poly::osc2SubLevel] == 0, "undo restores both silent sub levels");
    session.redo(); check (info().effect.values == patch.values, "redo restores both sub levels");
    const auto file = directory.getChildFile ("pulse.halftrack");
    ok (session.saveProject (file), "save pulse model");
    ok (session.loadProject (file), "reopen pulse model");
    check (info().effect.values == patch.values && info().automation.size() == 2, "both widths and lanes survived reopening");
    const auto editorWidths = [&] (bool measured) {
        for (bool compact : { false, true })
        {
            auto editor = makeNativeEffectEditor (session, info().id, compact);
            for (auto [legacy, native] : { std::pair { "osc1Width", "osc1PulsePosition" }, { "osc2Width", "osc2PulsePosition" } })
            {
                juce::Slider* a = nullptr;
                juce::Slider* b = nullptr;
                for (auto* child : editor->getChildren())
                {
                    if (child->getName() == legacy) a = dynamic_cast<juce::Slider*> (child);
                    if (child->getName() == native) b = dynamic_cast<juce::Slider*> (child);
                }
                check (a && b && a->isVisible() != measured && b->isVisible() == measured && a->getBounds() == b->getBounds(),
                       "only the active width control occupies each oscillator's editor cell");
            }
        }
    };
    editorWidths (true);
    const auto old = directory.getChildFile ("legacy-pulse.halftrack");
    writeProjectWithoutControl (file, old, "pulseModel");
    ok (session.loadProject (old), "reopen pulse without a source model");
    const auto legacy = info();
    check (legacy.effect.values[poly::pulseModel] == 0 && legacy.effect.values[poly::osc1Width] == .24f
           && legacy.automation.size() == 2 && legacy.automation[0].parameter == poly::osc1Width
           && std::abs (legacy.automation[0].lane.points[0].value - .12f) < 1e-5f
           && std::abs (legacy.automation[0].lane.points[1].value - .82f) < 1e-5f,
           "legacy pulse reopens with the classic waveform, original width and unchanged lane");
    editorWidths (false);
    const auto oneMissing = directory.getChildFile ("sub-one-missing.halftrack");
    const auto bothMissing = directory.getChildFile ("sub-legacy.halftrack");
    writeProjectWithoutControl (file, oneMissing, "osc1SubLevel");
    writeProjectWithoutControl (oneMissing, bothMissing, "osc2SubLevel");
    ok (session.loadProject (bothMissing), "open a project written before sub levels");
    check (info().effect.values[poly::osc1SubLevel] == 0 && info().effect.values[poly::osc2SubLevel] == 0,
           "old oscillator projects reopen with both sub sources silent");
}

void sawProject (const juce::File& directory)
{
    namespace poly = instruments::poly;
    Session session (false);
    ok (session.addMidiTrack ("Saw"), "add saw track");
    const auto track = session.snapshot().tracks.back().id;
    ok (session.setTrackInstrument (track, Kind::polySynth), "create saw model");
    const auto info = [&] { return session.snapshot().tracks.back().instrument; };
    auto patch = info().effect;
    check (patch.values[poly::sawModel] == 1 && patch.values[poly::osc1Shape] == 0 && patch.values[poly::osc2Shape] == 0,
           "fresh instrument selects the measured saw for both oscillators");
    patch.values[poly::osc1Detune] = 1;
    ok (session.setNativeEffectSettings (info().id, patch), "save explicit oscillator choices");
    const auto file = directory.getChildFile ("saw.halftrack");
    ok (session.saveProject (file), "save saw model");
    ok (session.loadProject (file), "reopen saw model");
    const auto fields = effectParameters (Kind::polySynth);
    const auto& q = fields[poly::filter1Q];
    check (validEffectParameterValue (q, 0.1) && validEffectParameterValue (q, 0.1000000014901161)
           && ! validEffectParameterValue (q, 0.0999999) && ! validEffectParameterValue (q, 1.0e200)
           && ! validEffectParameterValue (fields[poly::sawModel], 1.0000000001),
           "decimal resonance endpoints reopen at float precision and malformed choices remain invalid");
    check (info().effect.values == patch.values, "saved oscillator choices survive reopening");
    const auto old = directory.getChildFile ("legacy-saw.halftrack");
    writeProjectWithoutControl (file, old, "sawModel");
    ok (session.loadProject (old), "reopen legacy saw with explicit second oscillator");
    check (info().effect.values[poly::sawModel] == 0 && info().effect.values[poly::osc2Shape] == 0,
           "missing saw selector restores the classic generator and preserves explicit shapes");
    const auto oldDefaults = directory.getChildFile ("legacy-oscillator-defaults.halftrack");
    writeProjectWithoutControl (old, oldDefaults, "osc2Shape");
    ok (session.loadProject (oldDefaults), "open old instrument with implicit oscillator shape");
    check (info().effect.values[poly::sawModel] == 0 && info().effect.values[poly::osc2Shape] == 1,
           "older instrument without an explicit second shape retains its pulse");
}

void capturedSustain()
{
    namespace poly = instruments::poly;
    std::vector<std::uint32_t> words;
    for (float sampleRate : { 8000.f, 44100.f, 48000.f, 96000.f, 192000.f })
        for (float seconds : { .1f, .337f, 3.f, 10.f, 99.f, 982.432f, 1000.f })
            for (float start : { .125f, .375f, .75f, 1.f })
            {
                instruments::SustainSegment segment;
                segment.start (start, seconds, sampleRate);
                const auto capture = [&] (int frames)
                {
                    for (int n = 0; n < frames; ++n) segment.next();
                    words.push_back (std::bit_cast<std::uint32_t> (segment.value()));
                    words.push_back (static_cast<std::uint32_t> (segment.remainingFrames()));
                };
                for (int frames : { 0, 1, 9, 72, 257, 721, 551, 5200, 19873 })
                {
                    capture (frames);
                    if (segment.remainingFrames() == 0) break;
                }
                if (segment.remainingFrames() > 0)
                    for (float changed : { 14.125f, .175f, 1.05f })
                    {
                        segment.retime (changed, sampleRate);
                        capture (29);
                    }
            }
    check (words.size() == 3096 && juce::SHA256 (words.data(), words.size() * sizeof (words[0])).toHexString()
               == "b472c7d3a9c3514599a43065619d6c564fc0eee0a166e0ab8a15c1d35df5a746",
           "1,548 timed sustain levels and countdowns match the direct audio capture, including retimed held notes");

    struct Take { float position, seconds; std::array<double, 4> changes; };
    constexpr Take takes[] {
        { 1, 1000, { -.0124353, -.0261315, -.0510915, -.0861712 } },
        { .5f, 10.36926651f, { -1.5220012, -3.2086700, -6.3141763, -10.7569292 } },
        { .9f, 401.00476074f, { -.0373798, -.0786807, -.1542828, -.2612584 } }
    };
    auto patch = pureSine();
    patch.values[poly::ampPathMode] = 1;
    patch.values[poly::ampSustainTimed] = 1;
    patch.values[poly::ampDecay] = 1;
    bool match = true;
    for (const auto& take : takes)
    {
        const float seconds = effectProportionToValue (Kind::polySynth, poly::ampSustainSeconds, take.position);
        match = match && std::abs (seconds - take.seconds) <= take.seconds * 2e-6f;
        match = match && std::abs (effectValueToProportion (Kind::polySynth, poly::ampSustainSeconds, seconds) - take.position) < 2e-6f;
        patch.values[poly::ampSustainSeconds] = seconds;
        const auto held = play (patch, { { 0, 0, 69, 127 } }, 180000, 113);
        const auto level = [&] (int start) { return windowedLevel (held, 0, polyA4Hz, start, start + 3840); };
        const auto reference = level (2400);
        constexpr std::array frames { 26400, 52800, 100800, 168000 };
        for (size_t i = 0; i < frames.size(); ++i)
            match = match && std::abs (20.0 * std::log10 (level (frames[i]) / reference) - take.changes[i]) < .008;
    }
    check (match, "three four-second held notes reproduce the original sustain-control curves through Poly Synth");
    patch.values[poly::ampSustainSeconds] = .1f;
    const auto timed = play (patch, { { 0, 0, 69, 127 } }, 9600);
    patch.values[poly::ampSustainTimed] = 0;
    const auto held = play (patch, { { 0, 0, 69, 127 } }, 9600);
    check (timed.getMagnitude (0, 7200, 2400) == 0 && held.getMagnitude (0, 7200, 2400) > .01f,
           "a short timed sustain falls silent while Hold retains the existing note level");
}

void envelopeContours()
{
    namespace poly = instruments::poly;
    auto patch = pureSine();
    patch.values[poly::ampPathMode] = 1;
    patch.values[poly::osc2Enabled] = 0;
    patch.values[poly::amp1Attack] = .1261159629f;
    patch.values[poly::amp1Decay] = patch.values[poly::amp1Release] = .2826312482f;
    patch.values[poly::amp1Sustain] = 44.8f * (1.0f / 127.0f);
    const std::vector<Event> notes { { 0, 0, 69, 127 }, { 192000, 1, 69, 0 } };
    patch.values[poly::ampContour] = 1;
    const auto exponential = play (patch, notes, 209000, 113);
    patch.values[poly::ampContour] = 2;
    const auto linear = play (patch, notes, 209000, 113);
    struct Window { int start, end; double gain; };
    constexpr Window captures[] { { 1200, 2400, 6.779518 }, { 3600, 4800, 2.573933 },
        { 9600, 10800, -3.074270 }, { 14400, 15600, -3.142665 }, { 36000, 48000, -.016443 },
        { 96000, 120000, -.065100 }, { 193000, 194200, -2.686020 }, { 198200, 199400, -10.623035 } };
    for (const auto& window : captures)
    {
        double cross = 0, energy = 0;
        for (int i = window.start; i < window.end; ++i)
        {
            const double x = exponential.getSample (0, i), y = linear.getSample (0, i);
            cross += x * y; energy += y * y;
        }
        check (energy > 0 && std::abs (20.0 * std::log10 (cross / energy) - window.gain) < .045,
               "gated Poly Synth amplitude tracks both original envelope slopes at frame " + juce::String (window.start));
    }
    check (linear.getMagnitude (0, 206000, 2000) == 0 && exponential.getMagnitude (0, 206000, 2000) == 0,
           "the measured release ends in digital silence");
    patch.values[poly::voiceMode] = 0;
    patch.values[poly::ampContour] = 1;
    patch.values[poly::amp1Attack] = .005f;
    patch.values[poly::amp1Sustain] = 1;
    const std::vector<Event> reattack { { 0, 0, 69, 127 }, { 4000, 1, 69, 0 }, { 4020, 0, 69, 127 } };
    const auto repeated = play (patch, reattack, 4800, 113);
    const float before = repeated.getMagnitude (0, 3872, 128);
    check (before > .001f && repeated.getMagnitude (0, 4063, 7) < before * .018f
               && repeated.getMagnitude (0, 4220, 240) > before * .8f,
           "a second MIDI note during release fades the old envelope for one millisecond before the new attack");

}

void amplifierPlayback()
{
    namespace poly = instruments::poly;
    auto patch = pureSine();
    patch.values[poly::ampPathMode] = 1;
    patch.values[poly::osc1Enabled] = 1;
    patch.values[poly::osc2Enabled] = 0;
    patch.values[poly::ampPathLevel] = .474311769f;
    patch.values[poly::ampPathPan] = .5f;
    patch.values[poly::osc1SourceLevel] = .8062000275f;
    patch.values[poly::sourceMasterLevel] = .7047889829f;
    const auto voice = [&] (const auto& settings) { return play (settings, { { 0, 0, 69, 127 } }, 24000); };
    const auto baseline = voice (patch);
    const auto ref = windowedLevel (baseline, 0, polyA4Hz, 4800, 24000);
    check (ref > .04 && ref < .08, "matched stock oscillator and amplifier produce the captured range of sustained levels");
    struct Captured { size_t field; float value; std::array<double, 2> gainDb; };
    // The reference application rendered each isolated edit at identical track, voice and master settings.
    // Minus infinity represents a channel with only zero samples through the whole export.
    constexpr auto silence = -std::numeric_limits<double>::infinity();
    constexpr Captured changes[] {
        { poly::ampPathLevel, .7f, { 10.3231415, 10.3231415 } }, { poly::ampPathMode, 2, { silence, silence } },
        { poly::ampPathPan, 0, { 2.8684420, silence } }, { poly::ampPathPan, .25f, { 2.2649439, -5.3397038 } },
        { poly::ampPathPan, 1, { silence, 2.8684420 } }, { poly::osc1SourceLevel, .5f, { -15.0504245, -15.0504245 } },
        { poly::osc1SourceLevel, 1, { 9.5257168, 9.5257168 } }, { poly::sourceMasterLevel, .5f, { -6.0207655, -6.0207655 } },
        { poly::sourceMasterLevel, 1, { 6.0204343, 6.0204343 } }, { poly::osc1Enabled, 0, { silence, silence } }
    };
    for (const auto& change : changes)
    {
        auto changed = patch;
        changed.values[change.field] = change.value;
        const auto rendered = voice (changed);
        bool matches = true;
        for (int ch = 0; ch < 2; ++ch)
            if (change.gainDb[static_cast<size_t> (ch)] == silence)
                matches = matches && rendered.getMagnitude (ch, 0, rendered.getNumSamples()) == 0;
            else
            {
                const double relative = 20 * std::log10 (windowedLevel (rendered, ch, polyA4Hz, 4800, 24000) / ref);
                matches = matches && std::abs (relative - change.gainDb[static_cast<size_t> (ch)]) < .002;
            }
        check (matches, "isolating " + juce::String (effectParameters (patch.kind)[change.field].key)
                       + " at " + juce::String (change.value) + " matches both captured channel levels");
    }
}

void loudChord()
{
    namespace poly = instruments::poly;
    auto hot = pureSine();
    hot.values[poly::ampPathMode] = 1;
    hot.values[poly::ampPathPan] = .5;
    hot.values[poly::ampPathLevel] = hot.values[poly::osc1SourceLevel] = hot.values[poly::sourceMasterLevel] = 1;
    hot.values[poly::osc2Enabled] = 0;
    auto quiet = hot;
    quiet.values[poly::osc1Level] = 1.f / 64;
    constexpr int frames = 4096, block = 253;
    const auto a = play (quiet, { { 0, 0, 60, 127 } }, frames, block);
    const auto b = play (quiet, { { 0, 0, 69, 127 } }, frames, block);
    const auto both = play (hot, { { 0, 0, 60, 127 }, { 0, 0, 69, 127 } }, frames, block);
    int linearFrames = 0, shapedFrames = 0;
    double worst = 0;
    for (int c = 0; c < 2; ++c)
        for (int n = 0; n < frames; ++n)
        {
            const auto input = 64.f * (a.getSample (c, n) + b.getSample (c, n));
            const auto blockLength = std::min (block, frames - n / block * block);
            const bool tail = n % block >= blockLength / 4 * 4;
            const auto shaped = instruments::amplifier::hostOutputSample (input, tail);
            if (std::abs (input) >= .7f && std::abs (input) <= 2.8f) ++linearFrames;
            if (std::abs (input) > 2.8f) ++shapedFrames;
            worst = std::max (worst, std::abs (static_cast<double> (shaped - both.getSample (c, n))));
        }
    check (linearFrames > 100 && shapedFrames > 100 && worst < 4e-6,
           "summed voices retain the linear range and soft-limit above 2.8 across irregular blocks");
}

void amplifierProject (const juce::File& root)
{
    namespace poly = instruments::poly;
    Session session (false);
    ok (session.addMidiTrack ("Amplifier path"), "add amplifier test track");
    const auto track = session.snapshot().tracks.back().id;
    ok (session.setTrackInstrument (track, Kind::polySynth), "insert a new path amplifier");
    const auto info = [&] { return session.snapshot().tracks.back().instrument; };
    const auto factory = info().effect;
    check (factory.values[poly::ampPathMode] == 1 && factory.values[poly::ampPathLevel] == .474311769f
               && factory.values[poly::ampPathPan] == .5f, "new instruments use the stock enabled amplifier");
    check (factory.values[poly::filter24Model] == 1 && factory.values[poly::filterType] == 2
               && factory.values[poly::filter1CutoffHz] == 22000 && factory.values[poly::filter1Q] == .1f,
           "a fresh insert selects the observed four-pole filter at 22 kHz and Q 0.1");
    check (factory.values[poly::ampContour] == 1 && factory.values[poly::amp1Attack] == .005f
               && factory.values[poly::amp1Decay] == .6254525781f && factory.values[poly::amp1Sustain] == .5f
               && factory.values[poly::amp1Release] == .4999542534f, "fresh Amp 1 uses the captured exponential contour defaults");
    check (factory.values[poly::ampSustainTimed] == 1 && factory.values[poly::ampSustainSeconds] == 1000,
           "new instruments use the finite 1000-second sustain");
    {
        auto editor = makeNativeEffectEditor (session, info().id);
        juce::ComboBox* mode = nullptr;
        juce::Slider* pan = nullptr;
        juce::Slider* sustainTime = nullptr;
        juce::ComboBox* sustainMode = nullptr;
        juce::Slider* filterCutoff = nullptr;
        juce::Slider* filterQ = nullptr;
        juce::Slider* standardCutoff = nullptr;
        juce::Slider* shapedAttack = nullptr;
        juce::Slider* standardAttack = nullptr;
        juce::ComboBox* contour = nullptr;
        juce::ComboBox* filterModel = nullptr;
        for (auto* control : editor->getChildren())
        {
            if (control->getName() == "ampPathMode") mode = dynamic_cast<juce::ComboBox*> (control);
            if (control->getName() == "ampPathPan") pan = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "filter1CutoffHz") filterCutoff = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "cutoffHz") standardCutoff = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "filter1Q") filterQ = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "ampContour") contour = dynamic_cast<juce::ComboBox*> (control);
            if (control->getName() == "amp1Attack") shapedAttack = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "ampAttack") standardAttack = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "filter24Model") filterModel = dynamic_cast<juce::ComboBox*> (control);
            if (control->getName() == "ampSustainSeconds") sustainTime = dynamic_cast<juce::Slider*> (control);
            if (control->getName() == "ampSustainTimed") sustainMode = dynamic_cast<juce::ComboBox*> (control);
        }
        check (contour && shapedAttack && standardAttack && contour->getNumItems() == 3 && shapedAttack->isEnabled()
                   && ! standardAttack->isEnabled() && std::abs (shapedAttack->proportionOfLengthToValue (.4) - .126115963) < 1e-6,
               "new instruments expose the measured contour with the physical attack curve");
        check (mode && mode->getNumItems() == 3 && pan, "instrument editor exposes the signal path and pan");
        check (sustainTime && sustainMode && sustainMode->getNumItems() == 2
                   && std::abs (sustainTime->proportionOfLengthToValue (.5) - 10.36927) < .0001,
               "the amplifier editor exposes timed sustain with the measured knob midpoint");
        check (filterCutoff && filterQ && filterModel && filterModel->getNumItems() == 2
                   && std::abs (filterCutoff->proportionOfLengthToValue (.5) - 833.7823486) < .001
                   && std::abs (filterQ->proportionOfLengthToValue (.5) - 3.5621593) < .00001,
               "the editor exposes both low-pass models and the measured cutoff and resonance curves");
        check (filterCutoff->isEnabled() && standardCutoff && ! standardCutoff->isEnabled(),
               "a fresh insert exposes the active cutoff controls");
        filterModel->setSelectedId (1, juce::sendNotificationSync);
        check (standardCutoff->isEnabled() && ! filterCutoff->isEnabled() && ! filterQ->isEnabled(),
               "selecting the historical filter enables its existing controls");
        filterModel->setSelectedId (2, juce::sendNotificationSync);
        filterCutoff->setValue (22000, juce::sendNotificationSync);
        filterQ->setValue (2.75, juce::sendNotificationSync);
        check (info().effect.values[poly::filter24Model] == 1 && info().effect.values[poly::filter1CutoffHz] == 22000
                   && info().effect.values[poly::filter1Q] == 2.75f, "filter model and physical values reach session state");
        sustainMode->setSelectedId (1, juce::sendNotificationSync);
        sustainTime->setValue (5.25, juce::sendNotificationSync);
        check (info().effect.values[poly::ampSustainTimed] == 0 && info().effect.values[poly::ampSustainSeconds] == 5.25f,
               "the editor stores Hold and the typed duration in seconds");
        mode->setSelectedId (3, juce::sendNotificationSync);
        pan->setValue (.25, juce::sendNotificationSync);
        check (info().effect.values[poly::ampPathMode] == 2 && info().effect.values[poly::ampPathPan] == .25f,
               "editor mode and pan changes reach the instrument");
    }
    ok (session.setNativeEffectSettings (info().id, factory), "restore amplifier factory controls");
    auto altered = factory;
    altered.values[poly::ampContour] = 2;
    altered.values[poly::amp1Attack] = .126115963f;
    altered.values[poly::amp1Decay] = altered.values[poly::amp1Release] = .2826312482f;
    altered.values[poly::amp1Sustain] = .35f;
    altered.values[poly::filter24Model] = 1;
    altered.values[poly::filter1CutoffHz] = 833.7823486f;
    altered.values[poly::filter1Q] = 3.5621593f;
    altered.values[poly::ampSustainSeconds] = 10.36926651f;
    altered.values[poly::ampPathLevel] = .7f;
    altered.values[poly::ampPathPan] = .25f;
    ok (session.setNativeEffectSettings (info().id, altered), "change amplifier level and pan");
    session.undo();
    check (info().effect.values == factory.values, "undo restores the factory amplifier settings");
    session.redo();
    check (info().effect.values == altered.values, "redo restores both amplifier edits");
    ok (session.copyDeviceCompareState (info().id), "save an amplifier control comparison");
    const auto project = root.getChildFile ("voice-amplifier.halftrack");
    ok (session.saveProject (project), "save amplifier control values");
    ok (session.loadProject (project), "reopen amplifier control values");
    check (info().effect.values == altered.values, "project retains the complete amplifier configuration");
    const auto legacy = root.getChildFile ("legacy-voice-amplifier.halftrack");
    const auto oldContour = root.getChildFile ("legacy-amp-contour.halftrack");
    writeProjectWithoutControl (project, oldContour, "ampContour");
    ok (session.loadProject (oldContour), "reopen an instrument saved before the complete amplifier envelope");
    check (info().effect.values[poly::ampContour] == 0 && info().effect.values[poly::ampSustainTimed] == 1,
           "older projects retain their previous A/D/R shapes and timed sustain");
    const auto oldFilter = root.getChildFile ("legacy-filter-24.halftrack");
    writeProjectWithoutControl (project, oldFilter, "filter24Model");
    ok (session.loadProject (oldFilter), "reopen an instrument saved before the native four-pole model");
    check (info().effect.values[poly::filter24Model] == 0 && info().effect.values[poly::filterType] == 2,
           "old four-pole selections and their cutoff automation retain their existing model");
    auto oldSustain = root.getChildFile ("legacy-sustain.halftrack");
    writeProjectWithoutControl (project, oldSustain, "ampSustainTimed");
    ok (session.loadProject (oldSustain), "reopen an instrument from before timed sustain");
    check (info().effect.values[poly::ampSustainTimed] == 0 && info().effect.values[poly::ampPathMode] == 1,
           "an older native amplifier keeps its original indefinitely held sustain");
    writeProjectWithoutControl (project, legacy, "ampPathMode");
    ok (session.loadProject (legacy), "reopen a project from before the voice amplifier");
    check (info().effect.values[poly::ampPathMode] == 0, "missing project parameter preserves the historical voice mix");

    auto xml = juce::XmlDocument::parse (project);
    int removed = 0;
    for (auto* tr : xml->getChildByName ("EDIT")->getChildWithTagNameIterator ("TRACK"))
        for (auto* device : tr->getChildWithTagNameIterator ("PLUGIN"))
            if (auto* comparison = device->getChildByName ("HALFTRACKCOMPARESTATE"); comparison && comparison->hasAttribute ("ampPathMode"))
            {
                comparison->removeAttribute ("ampContour");
                comparison->removeAttribute ("filter24Model");
                comparison->removeAttribute ("ampSustainTimed");
                comparison->removeAttribute ("ampPathMode");
                comparison->removeAttribute ("osc2Level");
                ++removed;
            }
    const auto legacyComparison = root.getChildFile ("legacy-amplifier-comparison.halftrack");
    check (removed == 1 && xml->writeTo (legacyComparison), "write a legacy alternate device state");
    ok (session.loadProject (legacyComparison), "load an updated amplifier with a legacy alternate state");
    check (info().effect.values[poly::ampPathMode] == 1, "shown comparison uses the enabled amplifier");
    ok (session.switchDeviceCompareState (info().id), "switch to the older alternate amplifier state");
    check (info().effect.values[poly::ampContour] == 0 && info().effect.values[poly::filter24Model] == 0 && info().effect.values[poly::ampSustainTimed] == 0 && info().effect.values[poly::ampPathMode] == 0 && info().effect.values[poly::osc2Level] == .5f,
           "a legacy alternate state restores the historical voice mix and oscillator two trim");
    const auto preset = root.getChildFile ("amp.halftrackpreset");
    ok (session.setNativeEffectSettings (info().id, altered), "restore the enabled stage for a preset");
    ok (session.saveDevicePreset (info().id, preset, "Amplifier"), "save amplifier preset");
    xml = juce::XmlDocument::parse (preset);
    auto* settings = xml ? xml->getChildByName ("SETTINGS") : nullptr;
    check (settings && settings->hasAttribute ("ampPathMode"), "new presets carry the explicit amplifier mode");
    settings->removeAttribute ("ampContour");
    settings->removeAttribute ("filter24Model");
    settings->removeAttribute ("ampSustainTimed");
    settings->removeAttribute ("ampPathMode");
    settings->removeAttribute ("osc2Level");
    const auto oldPreset = root.getChildFile ("legacy-amp.halftrackpreset");
    check (xml->writeTo (oldPreset), "write an older preset fixture");
    juce::String id;
    ok (session.loadDevicePreset (static_cast<int> (session.snapshot().tracks.size()) - 1, oldPreset, id), "load the legacy amplifier preset");
    check (info().effect.values[poly::ampContour] == 0 && info().effect.values[poly::filter24Model] == 0 && info().effect.values[poly::ampSustainTimed] == 0 && info().effect.values[poly::ampPathMode] == 0 && info().effect.values[poly::osc2Level] == .5f,
           "a legacy preset preserves the historical voice mix and oscillator two trim");
}

void noiseColorProject (const juce::File& root)
{
    Session s (false);
    ok (s.addMidiTrack ("Noise"), "add noise instrument track");
    const auto track = s.snapshot().tracks.back().id;
    const auto field = effectParameterIndex (Kind::polySynth, "noiseColorHz");
    const auto index = static_cast<size_t> (field);
    ok (s.setTrackInstrument (track, Kind::polySynth), "insert a new Poly Synth");
    const auto info = [&] { return s.snapshot().tracks.back().instrument; };
    constexpr float factoryHz = 681.8681640625f;
    check (info().effect.values[index] == factoryHz, "new instruments use the measured factory Noise Color");
    {
        auto editor = makeNativeEffectEditor (s, info().id);
        juce::Slider* slider = nullptr;
        for (auto* child : editor->getChildren())
            if (child->getName() == "noiseColorHz") slider = dynamic_cast<juce::Slider*> (child);
        check (slider && slider->getDoubleClickReturnValue() == factoryHz && slider->getValue() == factoryHz,
               "Noise Color opens at its factory setting and resets there on double click");
        bool matches = true;
        for (float norm : { .125f, .25f, .5f, .75f, .875f })
        {
            const auto hz = effectProportionToValue (Kind::polySynth, field, norm);
            matches = matches && std::abs (slider->proportionOfLengthToValue (norm) - hz) < .001
                              && std::abs (slider->valueToProportionOfLength (hz) - norm) < 2e-6;
        }
        check (matches && slider->getTextFromValue (2500).containsIgnoreCase ("Hz"),
               "the editor uses the measured control curve and displays Hz");
        juce::String labels;
        for (const auto normalized : noiseColorPositions())
        {
            const auto hz = effectProportionToValue (Kind::polySynth, field, normalized);
            labels << slider->getTextFromValue (hz) << '\n';
        }
        check (juce::SHA256 (labels.toRawUTF8(), labels.getNumBytesAsUTF8()).toHexString()
                   == "8b0adb5e5a6f3368af3711653c2b96308f394be7ae0d37fe87e46e2f7bd4ac51",
               "all 1,031 Noise Color labels preserve the captured rounding, units and spacing");
        const auto oneAndAQuarter = slider->getValueFromText ("1.25 kHz");
        check (oneAndAQuarter == slider->getValueFromText ("1250 Hz") && std::abs (oneAndAQuarter - 1249.982177734375) < .0005,
               "equivalent Hz and kHz entries select the measured audio frequency");
        check (slider->getValueFromText ("unrecognized") == slider->getValue(), "invalid frequency text preserves the current value");
        slider->onDragStart();
        slider->setValue (slider->getValueFromText ("2500 Hz"), juce::sendNotificationSync);
        slider->onDragEnd();
        check (std::abs (info().effect.values[index] - 2499.062255859375) < .001,
               "typing a display frequency into the editor sets its mapped audio frequency");
    }
    auto manual = info().effect;
    manual.values[index] = 2500.f;
    ok (s.setNativeEffectSettings (info().id, manual), "set an exact manual frequency in the project model");
    ok (s.setDeviceAutomation (info().id, field, { false, { { 0, 100 }, { 4, 8000 } } }), "set two Noise Color automation frequencies");
    const auto project = root.getChildFile ("noise-color.halftrack");
    ok (s.saveProject (project), "save noise color and automation");
    ok (s.loadProject (project), "reopen noise color and automation");
    const auto recalled = info();
    check (recalled.effect.values[index] == 2500.f && recalled.automation.size() == 1
           && recalled.automation[0].parameter == field && recalled.automation[0].lane.points.size() == 2
           && std::abs (recalled.automation[0].lane.points[0].value - 100) < .002
           && std::abs (recalled.automation[0].lane.points[1].value - 8000) < .02,
           "manual Hz and normalized automation positions round-trip through a saved project");
    const auto legacy = root.getChildFile ("legacy-noise-color.halftrack");
    writeProjectWithoutControl (project, legacy, "noiseColorHz");
    ok (s.loadProject (legacy), "load a legacy synth project");
    check (info().effect.values[index] == 22000.f, "a missing Noise Color retains the legacy unfiltered setting");
}

void smartSlotPlayback()
{
    auto patch = unisonSine (Kind::polySynth, 2, 4); // Only two keys can own slots.
    patch.values[instruments::poly::unisonDetune] = 0;
    patch.values[instruments::poly::ampRelease] = 2000; // The previous pitch remains measurable for both scenarios.
    // A4 was played second and released first. A new pitch must replace its tail while A2 rings out.
    const auto byRelease = play (patch, { { 0, 0, 45, 127 }, { 1200, 0, 69, 127 }, { 4800, 1, 69, 0 },
                                          { 6000, 1, 45, 0 }, { 9600, 0, 81, 127 } }, 19200);
    // Bypass the oldest free slot when the incoming pitch and channel already own a released tail.
    const auto byIdentity = play (patch, { { 0, 0, 45, 127 }, { 1200, 0, 69, 127 }, { 4800, 1, 45, 0 },
                                           { 6000, 1, 69, 0 }, { 9600, 0, 69, 127 } }, 19200);
    for (int c = 0; c < 2; ++c)
    {
        check (amplitudeAt (byRelease, c, 110, 9600, 19200) > .48 * polySineLevel
               && amplitudeAt (byRelease, c, 440, 9600, 19200) < .004
               && amplitudeAt (byRelease, c, 880, 9600, 19200) > .8 * polySineLevel,
               "new pitch takes the earliest released slot and preserves the more recent tail");
        check (amplitudeAt (byIdentity, c, 110, 9600, 19200) > .4 * polySineLevel
               && amplitudeAt (byIdentity, c, 440, 9600, 19200) > .8 * polySineLevel,
               "re-pressing a released key reuses its slot and preserves the other key's tail");
    }
}

void monoPriorityPlayback()
{
    const auto field = effectParameterIndex (Kind::polySynth, "keyPriority");
    check (field >= 0, "Poly Synth exposes mono key priority");
    const auto priority = static_cast<size_t> (field);
    constexpr int window = 4800;
    const std::vector<Event> phrase {
        { 0, 0, 69, 127 }, { window, 0, 45, 127 }, { 2 * window, 0, 57, 127 }, { 3 * window, 0, 81, 127 },
        { 4 * window, 1, 57, 0 }, { 5 * window, 1, 81, 0 }, { 6 * window, 1, 45, 0 }, { 7 * window, 1, 69, 0 }
    };
    constexpr std::array<std::array<int, 7>, 3> sounding {{
        { 69, 69, 69, 81, 81, 69, 69 }, // High
        { 69, 45, 45, 45, 45, 45, 69 }, // Low
        { 69, 45, 57, 81, 81, 45, 69 }  // Last
    }};
    for (int mode : { 0, 1 })
        for (size_t i = 0; i < sounding.size(); ++i)
        {
            auto patch = pureSine();
            patch.values[instruments::poly::voiceMode] = static_cast<float> (mode);
            patch.values[instruments::poly::ampRelease] = 1;
            patch.values[priority] = static_cast<float> (i);
            const auto out = play (patch, phrase, 8 * window);
            bool matches = true;
            for (int channel = 0; channel < 2; ++channel)
            {
                for (size_t n = 0; n < sounding[i].size(); ++n)
                    for (int key : { 45, 57, 69, 81 })
                    {
                        const int start = static_cast<int> (n) * window;
                        const auto level = amplitudeAt (out, channel, hz (key), start, start + window);
                        matches = matches && (key == sounding[i][n] ? level > .96 * polySineLevel : level < .022 * polySineLevel);
                    }
                matches = matches && out.getMagnitude (channel, 7 * window + 1000, 3000) < 1e-6f;
            }
            check (matches, "held-key priority " + juce::String (static_cast<int> (i))
                    + " selects the audible pitch through overlapping notes and releases in voice mode " + juce::String (mode));
        }
    auto poly = pureSine();
    poly.values[priority] = 0;
    const auto high = play (poly, phrase, 8 * window);
    poly.values[priority] = 1;
    check (identical (high, play (poly, phrase, 8 * window)), "mono key priority leaves a multi-voice chord unchanged");
}

void capturedMonoNoteChanges()
{
    using Priority = instruments::MonoKeyPriority;
    const auto record = [] (juce::MemoryBlock& bytes, std::span<const Event> events)
    {
        for (const auto mode : { Priority::Mode::high, Priority::Mode::low, Priority::Mode::last })
        {
            Priority state;
            for (const auto& e : events)
            {
                const Priority::Key key { e.channel, e.a };
                const auto change = e.type == 0 ? state.press (mode, key, e.b / 127.f) : state.lift (mode, key);
                const std::array<int, 5> fields { change.stopped.channel, change.stopped.note, change.started.channel,
                                                 change.started.note, static_cast<int> (std::lround (127 * change.velocity)) };
                for (int field : fields)
                {
                    const auto byte = static_cast<std::uint8_t> (field);
                    bytes.append (&byte, 1);
                }
            }
        }
    };
    juce::MemoryBlock histories, ties, overflow;
    constexpr std::array vocabulary { Event { 0, 0, 57, 41, 2 }, Event { 0, 0, 68, 81, 3 },
                                      Event { 0, 1, 57, 17, 2 }, Event { 0, 1, 68, 21, 3 } };
    for (int pattern = 0; pattern < 256; ++pattern)
    {
        std::array<Event, 4> phrase;
        for (int i = 0; i < 4; ++i)
            phrase[static_cast<size_t> (i)] = vocabulary[static_cast<size_t> ((pattern >> (6 - 2 * i)) & 3)];
        record (histories, phrase);
    }
    constexpr std::array pitches { 60, 60, 63 };
    constexpr std::array channels { 2, 3, 1 };
    std::array order { 0, 1, 2 };
    do
    {
        std::array release { 0, 1, 2 };
        do
        {
            std::vector<Event> phrase;
            for (auto i : order) phrase.push_back ({ 0, 0, pitches[i], 45 + i * 27, channels[i] });
            for (auto i : release) phrase.push_back ({ 0, 1, pitches[i], 10 + i * 7, channels[i] });
            record (ties, phrase);
        } while (std::next_permutation (release.begin(), release.end()));
    } while (std::next_permutation (order.begin(), order.end()));
    for (bool descending : { false, true })
    {
        std::vector<Event> phrase;
        for (int i = 0; i < 19; ++i)
        {
            const int note = descending ? 58 - i : 40 + i;
            phrase.push_back ({ 0, 0, note, 30 + note % 50, 1 + note % 3 });
        }
        for (int i = 0; i < 19; ++i)
        {
            const int note = descending ? 40 + i : 58 - i;
            phrase.push_back ({ 0, 1, note, 55, 1 + note % 3 });
        }
        record (overflow, phrase);
    }
    check (juce::SHA256 (histories).toHexString() == "0ce89f350818f009896c27070f33af49d88de75c5adc97e817f28941a4fcca52",
           "3,072 captured mono note changes agree across repeated notes and stray releases");
    check (juce::SHA256 (ties).toHexString() == "111cf758bf719e3ced867d6aca7e0d1aad8b88af5bf0cdc4da286c60f7bf2ef5",
           "648 captured equal-pitch transitions agree across MIDI channels and press/release order");
    check (juce::SHA256 (overflow).toHexString() == "8590b022e358901ca1814ce11bc99db1ad6b36477d155230691f4f50b11c0a69",
           "228 captured note changes agree when the sixteen-key memory overflows");
}

void monoPriorityTransitions()
{
    auto patch = pureSine();
    patch.values[instruments::poly::voiceMode] = 0;
    patch.values[instruments::poly::ampRelease] = 1;
    patch.values[instruments::poly::velocityAmp] = 1;
    const auto priority = static_cast<size_t> (effectParameterIndex (Kind::polySynth, "keyPriority"));
    constexpr int window = 4800;
    for (int mode : { 0, 1 })
    {
        patch.values[priority] = static_cast<float> (mode);
        const int winning = mode == 0 ? 81 : 45, suppressed = mode == 0 ? 45 : 81;
        const auto sound = play (patch, { { 0, 0, 57, 24 }, { window, 0, winning, 110 },
                                         { 2 * window, 0, suppressed, 70 }, { 3 * window, 1, winning, 10 } }, 4 * window);
        check (std::abs (windowedLevel (sound, 0, polyA3Hz, 3 * window, 4 * window) - polySineLevel * 70 / 127.0) < 1e-5,
               "a resumed mono note uses the most recent attack velocity, including a suppressed key");
    }
    patch.values[priority] = 2;
    patch.values[instruments::poly::velocityAmp] = 0;
    for (int controller : { 120, 123 })
    {
        const auto sound = play (patch, { { 0, 0, 45, 127, 1 }, { window, 0, 57, 127, 2 },
                                         { 2 * window, 0, 69, 127, 2 }, { 3 * window, 2, controller, 0, 2 },
                                         { 4 * window, 1, 45, 10, 1 } }, 5 * window);
        check (amplitudeAt (sound, 0, 110, 3 * window, 4 * window) > .96 * polySineLevel
               && sound.getMagnitude (0, 4 * window + 1000, 3000) < 1e-6,
               "channel-specific panic restores the other held channel and clears the addressed channel");
    }
    InstrumentDSP dsp;
    dsp.prepare (rate, patch.kind);
    dsp.configure (patch);
    dsp.noteOn (1, 69, 1);
    juce::AudioBuffer<float> output (2, 3 * window);
    output.clear();
    const auto render = [&] (int at) { dsp.render (output.getWritePointer (0, at), output.getWritePointer (1, at), window); };
    render (0);
    dsp.configure (patch);
    render (window);
    patch.values[priority] = 0;
    dsp.configure (patch);
    render (2 * window);
    check (amplitudeAt (output, 0, 440, window, 2 * window) > .96 * polySineLevel && output.getMagnitude (0, 2 * window + 1000, 3000) < 1e-6,
           "changing the mono priority flushes the held note while repeating the setting preserves it");
}

void monoPriorityProject (const juce::File& root)
{
    Session session (false);
    ok (session.addMidiTrack ("Key priority"), "add key priority track");
    const auto track = session.snapshot().tracks.back().id;
    ok (session.setTrackInstrument (track, Kind::polySynth), "insert key priority instrument");
    const auto instrument = [&] { return session.snapshot().tracks.back().instrument; };
    const auto field = effectParameterIndex (Kind::polySynth, "keyPriority");
    const auto index = static_cast<size_t> (field);
    {
        auto editor = makeNativeEffectEditor (session, instrument().id);
        juce::ComboBox* control = nullptr;
        for (auto* child : editor->getChildren())
            if (child->getName() == "keyPriority") control = dynamic_cast<juce::ComboBox*> (child);
        check (control && control->getNumItems() == 3 && control->getItemText (0) == "High"
               && control->getItemText (1) == "Low" && control->getItemText (2) == "Last"
               && control->getSelectedId() == 3 && instrument().effect.values[index] == 2.f,
               "the instrument editor opens on the factory Last key priority");
        control->setSelectedId (2, juce::sendNotificationSync);
        check (instrument().effect.values[index] == 1.f, "selecting Low updates the instrument state");
    }
    session.undo();
    check (instrument().effect.values[index] == 2.f, "undo restores Last priority");
    session.redo();
    check (instrument().effect.values[index] == 1.f, "redo restores Low priority");
    const auto file = root.getChildFile ("key-priority.halftrack");
    ok (session.saveProject (file), "save Low key priority");
    ok (session.loadProject (file), "reopen Low priority project");
    check (instrument().effect.values[index] == 1.f, "Low priority reopens on the project instrument");
    const auto legacy = root.getChildFile ("legacy-key-priority.halftrack");
    writeProjectWithoutControl (file, legacy, "keyPriority");
    ok (session.loadProject (legacy), "load legacy key priority project");
    check (instrument().effect.values[index] == 2.f, "older projects reopen with Last key priority");
}

void unisonLayoutEdits()
{
    constexpr int changeAt = 1200, frames = 7200;
    for (bool changeLayers : { false, true })
    {
        auto s = unisonSine (Kind::polySynth, 3, 2);
        InstrumentDSP dsp;
        dsp.prepare (rate, s.kind);
        dsp.configure (s);
        juce::AudioBuffer<float> actual (2, frames); actual.clear();
        dsp.noteOn (1, 69, 1);
        dsp.controlChange (1, 64, 127);
        dsp.noteOn (1, 76, 1);
        dsp.noteOff (1, 76); // One physically held key, one held by the pedal.
        dsp.render (actual.getWritePointer (0), actual.getWritePointer (1), changeAt);
        const auto released = play (s, { { 0, 0, 69, 127 }, { 0, 0, 76, 127 }, { changeAt, 1, 69, 0 }, { changeAt, 1, 76, 0 } }, frames);
        if (changeLayers) s.values[instruments::poly::unison] = 3;
        else s.values[instruments::poly::voiceMode] = 2;
        dsp.configure (s);
        dsp.render (actual.getWritePointer (0, changeAt), actual.getWritePointer (1, changeAt), frames - changeAt);
        check (identical (actual, released) && actual.getMagnitude (0, changeAt, 128) > .01 && dsp.activeVoices() == 0,
               juce::String (changeLayers ? "layer count" : "polyphony") + " edit releases held and pedalled keys through their original layer pitches");
    }
    auto s = unisonSine (Kind::polySynth, 3, 2);
    InstrumentDSP dsp;
    dsp.prepare (rate, s.kind);
    dsp.configure (s);
    dsp.noteOn (1, 69, 1);
    juce::AudioBuffer<float> actual (2, frames); actual.clear();
    dsp.render (actual.getWritePointer (0), actual.getWritePointer (1), changeAt);
    const auto uninterrupted = play (s, { { 0, 0, 69, 127 } }, frames);
    s.values[instruments::poly::cutoff] = 8000; // Filter is bypassed.
    dsp.configure (s);
    dsp.render (actual.getWritePointer (0, changeAt), actual.getWritePointer (1, changeAt), frames - changeAt);
    check (identical (actual, uninterrupted) && dsp.activeVoices() == 1, "an unrelated edit preserves a held unison note sample for sample");
}

void fmTests()
{
    const auto carrier = play (pureSine (Kind::fmSynth), { { 0, 0, 69, 127 } }, 4800);
    check (maxError (carrier, [] (int, int n) { return .25 * std::sin (2 * pi * 440 * n / rate); }, 0, 4800) < 2e-6, "single additive operator is a closed-form sine");
    const auto bessel = play (with (Kind::fmSynth, { { "opACoarse", 4 }, { "opAAttack", 0 }, { "opASustain", 1 }, { "opBCoarse", 1 }, { "opBLevel", (float) (1 / (2 * pi)) },
                                                     { "opBAttack", 0 }, { "opBSustain", 1 }, { "velocityLevel", 0 } }), { { 0, 0, 45, 127 } }, 48000);
    bool sidebands = true;
    for (int n = 0; n <= 2; ++n)
        for (int side : { -1, 1 })
            sidebands = sidebands && std::abs (amplitudeAt (bessel, 0, 110.0 * (4 + side * n), 24000, 48000) - .25 * besselJ (n, 1)) < 5e-4;
    check (sidebands, "phase modulation index 1 produces Bessel J0/J1/J2 sideband amplitudes");
    const auto sub = play (with (Kind::fmSynth, { { "opACoarse", 0 }, { "opAAttack", 0 }, { "opASustain", 1 }, { "opBLevel", 0 }, { "velocityLevel", 0 } }), { { 0, 0, 69, 127 } }, 24000);
    check (std::abs (amplitudeAt (sub, 0, 220, 0, 24000) - .25) < 1e-3, "coarse ratio zero plays half the note frequency");
    const auto pure = play (with (Kind::fmSynth, { { "opALevel", 0 }, { "opBLevel", 0 }, { "opDLevel", 1 }, { "opDAttack", 0 }, { "opDSustain", 1 }, { "velocityLevel", 0 }, { "algorithm", 10 } }), { { 0, 0, 57, 127 } }, 48000);
    const auto fed = play (with (Kind::fmSynth, { { "opALevel", 0 }, { "opBLevel", 0 }, { "opDLevel", 1 }, { "opDAttack", 0 }, { "opDSustain", 1 }, { "velocityLevel", 0 }, { "algorithm", 10 }, { "feedback", .6f } }), { { 0, 0, 57, 127 } }, 48000);
    check (amplitudeAt (pure, 0, 440, 24000, 48000) < 1e-4 && amplitudeAt (fed, 0, 440, 24000, 48000) > 1e-3, "operator feedback adds harmonics");
    const auto soft = play (with (Kind::fmSynth, { { "opAAttack", 0 }, { "opASustain", 1 }, { "opBLevel", 0 }, { "velocityLevel", 1 } }), { { 0, 0, 69, 64 } }, 24000);
    check (std::abs (amplitudeAt (soft, 0, 440, 0, 24000) - .25 * 64 / 127) < 1e-3, "full velocity sensitivity scales level linearly");
    InstrumentDSP limited; limited.prepare (rate, Kind::fmSynth); limited.configure (with (Kind::fmSynth, { { "voices", 0 } }));
    for (int n = 0; n < 5; ++n) limited.noteOn (1, 60 + n, 1);
    check (limited.activeVoices() == 4, "four-voice FM limit holds");
    for (int algorithm = 0; algorithm < 11; ++algorithm)
    {
        const auto out = play (with (Kind::fmSynth, { { "algorithm", (float) algorithm }, { "opCLevel", .5f }, { "opDLevel", .5f } }), { { 0, 0, 60, 100 }, { 9600, 1, 60, 0 } }, 48000);
        check (out.getMagnitude (0, 9600) > .01 && out.getMagnitude (0, 44000, 4000) < 1e-3, "algorithm " + juce::String (algorithm + 1) + " sounds and releases");
    }
}

void drumTests()
{
    const auto kit = defaultEffectSettings (Kind::drumKit);
    for (size_t pad = 0; pad < instruments::drums::notes.size(); ++pad)
    {
        const auto hit = play (kit, { { 0, 0, instruments::drums::notes[pad], 120 } }, 48000);
        check (hit.getMagnitude (0, 4800) > .01 && std::isfinite (hit.getRMSLevel (0, 0, 48000)), "pad " + juce::String (instruments::drums::notes[pad]) + " sounds");
    }
    check (play (kit, { { 0, 0, 60, 120 } }, 4800).getMagnitude (0, 4800) == 0, "an unmapped note is silent");
    const auto period = [] (const juce::AudioBuffer<float>& a, int start, int end)
    {
        std::vector<double> crossings;
        for (int n = start + 1; n < end; ++n) if (a.getSample (0, n - 1) < 0 && a.getSample (0, n) >= 0) crossings.push_back (n - a.getSample (0, n) / (a.getSample (0, n) - a.getSample (0, n - 1)));
        return crossings.size() < 2 ? 0.0 : (crossings.back() - crossings.front()) / (crossings.size() - 1);
    };
    const auto low = play (with (Kind::drumKit, { { "kickTone", 0 } }), { { 0, 0, 36, 120 } }, 24000), high = play (with (Kind::drumKit, { { "kickTone", 0 }, { "kickTune", 12 } }), { { 0, 0, 36, 120 } }, 24000);
    const auto ratio = period (low, 7200, 12000) / period (high, 7200, 12000);
    check (std::abs (ratio - 2) < .03 && std::abs (rate / period (low, 9600, 14400) - 50) < 1.5, "kick settles near 50 Hz and tune +12 doubles its pitch");
    const auto shortKick = play (kit, { { 0, 0, 36, 120 } }, 48000), longKick = play (with (Kind::drumKit, { { "kickDecay", 2 } }), { { 0, 0, 36, 120 } }, 48000);
    check (energy (longKick, 19200, 38400) > 3 * energy (shortKick, 19200, 38400), "longer decay sustains the body");
    const auto open = play (kit, { { 0, 0, 46, 120 } }, 24000), choked = play (kit, { { 0, 0, 46, 120 }, { 2400, 0, 42, 120 } }, 24000);
    check (energy (choked, 9600, 24000) < .01 * energy (open, 9600, 24000), "closed hat chokes a ringing open hat");
    check (play (with (Kind::drumKit, { { "snareLevel", 0 } }), { { 0, 0, 38, 120 } }, 4800).getMagnitude (0, 4800) == 0, "zero pad level is silent");
    const auto loud = play (kit, { { 0, 0, 38, 127 } }, 4800), quiet = play (kit, { { 0, 0, 38, 64 } }, 4800);
    check (std::abs (quiet.getMagnitude (0, 4800) / loud.getMagnitude (0, 4800) - 64.0 / 127) < 1e-3, "velocity scales a pad linearly");
    const std::vector<Event> pattern { { 0, 0, 36, 120 }, { 0, 0, 42, 90 }, { 6000, 0, 42, 90 }, { 12000, 0, 38, 110 }, { 12000, 0, 42, 90 }, { 18000, 0, 46, 90 } };
    check (identical (play (kit, pattern, 30000, 1), play (kit, pattern, 30000, 333)), "kit renders identically for any block partition");
}

void wavetableTests()
{
    const auto sine = play (pureSine (Kind::wavetableSynth), { { 0, 0, 69, 127 } }, 9600);
    check (maxError (sine, [] (int, int n) { return .25 * std::sin (2 * pi * 440 * n / rate); }, 0, 9600) < 2e-4, "basic table position zero is a sine");
    const auto square = play (with (Kind::wavetableSynth, { { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "velocityAmp", 0 }, { "osc1Position", 1 } }), { { 0, 0, 45, 127 } }, 48000);
    const auto h1 = amplitudeAt (square, 0, 110, 24000, 48000);
    check (std::abs (amplitudeAt (square, 0, 330, 24000, 48000) / h1 - 1.0 / 3) < .01 && amplitudeAt (square, 0, 220, 24000, 48000) < 1e-3 * h1, "basic table position one is an odd-harmonic square");
    const auto top = play (with (Kind::wavetableSynth, { { "filterType", 0 }, { "ampAttack", 0 }, { "ampSustain", 1 }, { "osc1Position", .667f } }), { { 0, 0, 120, 127 } }, 48000);
    check (amplitudeAt (top, 0, 48000 - 3 * hz (120), 24000, 48000) < 1e-3 && amplitudeAt (top, 0, hz (120), 24000, 48000) > .05, "high notes use a band-limited level without aliasing");
    for (int table = 0; table < instruments::wavetable::tableCount; ++table)
        for (float position : { 0.0f, .3f, .7f, 1.0f })
        {
            const auto out = play (with (Kind::wavetableSynth, { { "osc1Table", (float) table }, { "osc1Position", position }, { "ampAttack", 0 }, { "ampSustain", 1 } }), { { 0, 0, 57, 127 } }, 9600);
            check (out.getMagnitude (0, 9600) > .01 && out.getMagnitude (0, 9600) < 1, "table " + juce::String (table) + " position " + juce::String (position) + " is audible and bounded");
        }
    const auto wide = play (with (Kind::wavetableSynth, { { "unison", 2 }, { "ampAttack", 0 }, { "ampSustain", 1 } }), { { 0, 0, 57, 127 } }, 9600);
    double stereo = 0; for (int n = 0; n < 9600; ++n) stereo = std::max (stereo, (double) std::abs (wide.getSample (0, n) - wide.getSample (1, n)));
    check (stereo > .01, "unison spread differs between channels");
}

juce::AudioBuffer<float> read (const juce::File& f)
{
    juce::AudioFormatManager formats; formats.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    check (r != nullptr, "read render"); juce::AudioBuffer<float> x (2, (int) r->lengthInSamples); r->read (&x, 0, x.getNumSamples(), 0, true, true); return x;
}
double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    if (a.getNumSamples() != b.getNumSamples()) return 1e9;
    double worst = 0; for (int c = 0; c < 2; ++c) for (int n = 0; n < a.getNumSamples(); ++n) worst = std::max (worst, (double) std::abs (a.getSample (c, n) - b.getSample (c, n)));
    return worst;
}
void engineTests (const juce::File& root)
{
    Session s (false); ok (s.addMidiTrack ("Keys"), "add MIDI track"); const int track = (int) s.snapshot().tracks.size() - 1;
    const auto trackId = s.snapshot().tracks.back().id;
    ok (s.addMidiClip (trackId, 0, 4), "add clip");
    { const auto snapshot = s.snapshot(); ok (s.addMidiNote (snapshot.tracks.back().clips[0].id, 69, 0, 1, 1), "add A4"); }
    const auto builtIn = root.getChildFile ("built-in.wav"), native = root.getChildFile ("native.wav"), other = root.getChildFile ("other.wav");
    ok (s.exportWav (builtIn, 48000, 24, .5), "render built-in synth");
    check (s.setTrackInstrument (s.snapshot().tracks[0].id, Kind::polySynth).failed(), "audio tracks reject instruments");
    check (s.setTrackInstrument (trackId, Kind::chorus).failed(), "audio effects are not instruments");
    ok (s.setTrackInstrument (trackId, Kind::polySynth), "choose Poly Synth");
    auto snapshot = s.snapshot();
    check (snapshot.tracks.back().instrument.isNativeEffect && snapshot.tracks.back().instrument.effect.kind == Kind::polySynth && snapshot.tracks.back().plugins.empty(), "instrument is reported separately from chain devices");
    ok (s.setNativeEffectSettings (snapshot.tracks.back().instrument.id, pureSine()), "configure a sine voice");
    ok (s.exportWav (native, 48000, 24, .5), "render Poly Synth");
    const auto rendered = read (native);
    const auto directA4 = play (pureSine(), { { 0, 0, 69, 127 } }, 24000);
    check (maxError (rendered, [&] (int c, int n) { return directA4.getSample (c, n); }, 0, 23900) < 2e-7, "engine render reproduces the direct Poly Synth samples");
    const auto history = s.canUndo(); ok (s.setTrackInstrument (trackId, Kind::polySynth), "re-choosing the same instrument is a no-op");
    check (history == s.canUndo() && ! s.canRedo(), "no-op instrument choice leaves history unchanged");
    s.undo(); s.undo(); ok (s.exportWav (other, 48000, 24, .5), "render after undoing the instrument change");
    check (difference (read (other), read (builtIn)) == 0 && ! s.snapshot().tracks.back().instrument.isNativeEffect, "undo restores the built-in synth bit-identically");
    s.redo(); s.redo(); ok (s.exportWav (other, 48000, 24, .5), "render after redo"); check (difference (read (other), rendered) == 0, "redo restores the configured instrument");
    ok (s.addNativeEffect (track, Kind::pitch), "insert a MIDI effect"); ok (s.addNativeEffect (track, Kind::saturator), "insert an audio effect");
    snapshot = s.snapshot();
    ok (s.setNativeEffectSettings (snapshot.tracks.back().plugins[0].id, with (Kind::pitch, { { "semitones", -12 } })), "transpose down an octave");
    ok (s.setNativeEffectSettings (snapshot.tracks.back().plugins[1].id, with (Kind::saturator, { { "mix", 0 } })), "keep the audio path dry");
    ok (s.setTrackInstrument (trackId, Kind::fmSynth), "switch to FM Synth"); ok (s.setTrackInstrument (trackId, Kind::polySynth), "switch back to Poly Synth");
    snapshot = s.snapshot();
    check (snapshot.tracks.back().plugins.size() == 2 && snapshot.tracks.back().plugins[0].effect.kind == Kind::pitch && snapshot.tracks.back().plugins[1].effect.kind == Kind::saturator,
           "instrument changes keep MIDI effects before and audio devices after the instrument");
    ok (s.setNativeEffectSettings (snapshot.tracks.back().instrument.id, pureSine()), "configure the new instance");
    ok (s.exportWav (other, 48000, 24, .5), "render through the MIDI effect");
    const auto directA3 = play (pureSine(), { { 0, 0, 57, 127 } }, 24000);
    check (maxError (read (other), [&] (int c, int n) { return directA3.getSample (c, n); }, 0, 23900) < 2e-7, "MIDI effects feed the native instrument");
    const auto project = root.getChildFile ("instrument.halftrack"); ok (s.saveProject (project), "save instrument project"); ok (s.loadProject (project), "reopen instrument project");
    snapshot = s.snapshot();
    check (snapshot.tracks.back().instrument.effect.kind == Kind::polySynth && snapshot.tracks.back().instrument.effect.values == pureSine().values, "instrument and settings reopen");
    ok (s.exportWav (native, 48000, 24, .5), "render reopened project"); check (difference (read (native), read (other)) == 0, "reopened instrument renders identically");
    juce::String copy; ok (s.duplicateTrack (snapshot.tracks.back().id, copy), "duplicate the instrument track");
    check (s.snapshot().tracks.back().instrument.effect.kind == Kind::polySynth, "duplicates copy the native instrument");
    ok (s.showInstrumentEditor (track), "instrument editor window opens"); s.closePluginEditors();
    check (s.showInstrumentEditor (0).failed(), "audio tracks have no native instrument editor");
    Session drums (false); ok (drums.addMidiTrack ("Drums"), "add drum track"); const auto drumId = drums.snapshot().tracks.back().id;
    ok (drums.setTrackInstrument (drumId, Kind::drumKit), "choose Drum Kit"); ok (drums.addMidiClip (drumId, 0, 4), "add pattern clip");
    { const auto snap = drums.snapshot(); for (int step = 0; step < 8; ++step) ok (drums.addMidiNote (snap.tracks.back().clips[0].id, step % 2 ? 42 : 36, step * .5, .25, .9f), "write drum step"); }
    const auto beat = root.getChildFile ("beat.wav"); ok (drums.exportWav (beat, 48000, 24, .5), "render drum pattern");
    const auto pattern = read (beat);
    check (pattern.getMagnitude (0, 0, 2400) > .05 && pattern.getMagnitude (0, 12000, 2400) > .01, "drum kit renders kicks and hats through the engine");
    for (int kind = 0; kind < Session::deviceKindCount; ++kind)
    {
        if (! effectIsInstrument (static_cast<Kind> (kind)) || Session::isRackKind (static_cast<Kind> (kind))) continue;
        ok (drums.setTrackInstrument (drumId, static_cast<Kind> (kind)), "choose " + juce::String (effectName (static_cast<Kind> (kind))));
        ok (drums.exportWav (beat, 48000, 24, .5), "render with every instrument");
        // Samplers without samples are silent by design; the sampler suite covers loaded playback.
        if (static_cast<Kind> (kind) == Kind::sampler || static_cast<Kind> (kind) == Kind::drumSampler)
            check (read (beat).getMagnitude (0, read (beat).getNumSamples()) == 0, juce::String (effectName (static_cast<Kind> (kind))) + " without samples is silent");
        else check (read (beat).getMagnitude (0, read (beat).getNumSamples()) > .01, juce::String (effectName (static_cast<Kind> (kind))) + " is audible through the engine");
    }
    ok (drums.setTrackInstrument (drumId, std::nullopt), "restore the built-in synth");
    check (! drums.snapshot().tracks.back().instrument.isNativeEffect, "built-in synth is restored");
}
}
int renderPolyOscillatorFixture (const juce::File& directory, bool pitchSweep, int shape, bool subLevels)
{
    const bool saw = shape == 0;
    try
    {
        check (std::filesystem::create_directory (std::filesystem::u8path (directory.getFullPathName().toRawUTF8())),
               "create a new output directory for the oscillator fixture");
        Session session (false);
        session.setTempo (120);
        ok (session.setTimeSignature (4, 4), "set four beats per bar");
        ok (session.addMidiTrack (shape == 1 ? "Pulse" : saw ? "Saw" : "Sine"), "add fixture track");
        const auto tracks = session.snapshot().tracks;
        const auto id = tracks.back().id;
        const auto index = static_cast<int> (tracks.size() - 1);
        ok (session.setTrackGain (index, 0), "set track to unity");
        ok (session.setTrackPan (index, 0), "center track pan");
        ok (session.setMasterGain (0), "set main output to unity");
        ok (session.setTrackInstrument (id, Kind::polySynth), "set Poly Synth");
        auto synth = with (Kind::polySynth, { { "osc1Shape", 3 }, { "osc1Level", 1 }, { "osc2Level", 1 },
                { "osc1Octave", 0 }, { "osc1Semitone", 0 }, { "osc1Detune", 0 }, { "noiseLevel", 0 }, { "unison", 0 },
                { "velocityAmp", 0 }, { "velocityCutoff", 0 }, { "lfoPitch", 0 }, { "lfoCutoff", 0 }, { "lfoAmp", 0 },
                { "glideMs", 0 }, { "filterEnvelope", 0 }, { "keyTracking", 0 }, { "resonance", 0 },
                { "filterType", 2 }, { "cutoffHz", 20000 }, { "ampAttack", 0 }, { "ampDecay", 1 },
                { "ampSustain", 1 }, { "ampRelease", 1 }, { "volumeDb", 0 },
                { "ampPathMode", 1 }, { "ampPathLevel", .474311769f }, { "ampPathPan", .5f },
                { "osc1Enabled", 1 }, { "osc2Enabled", 0 }, { "osc1SourceLevel", .8062000275f },
                { "osc2SourceLevel", .8062000275f }, { "sourceMasterLevel", .7047889829f } });
        synth.values[instruments::poly::osc1Shape] = static_cast<float> (shape);
        ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, synth), "configure single oscillator and low-pass filter");
        ok (session.addMidiClip (id, 0, 16), "add four-bar clip");
        const auto clip = session.snapshot().tracks.back().clips.at (0).id;
        constexpr std::array notes { 69, 57, 60, 61, 67, 81 };
        if (pitchSweep)
            for (size_t i = 0; i < notes.size(); ++i)
                ok (session.addMidiNote (clip, notes[i], .5 + 2.5 * i, 2, 1), "add pitch fixture note " + juce::String (notes[i]));
        else
            ok (session.addMidiNote (clip, 69, 2, 8, 1), "add A4 at beat two for eight beats");
        Session::AudioExportSettings settings;
        settings.bitDepth = 24;
        settings.timeRange = juce::Range<double> (0., 8.);
        if (subLevels)
        {
            using namespace instruments::poly;
            settings.sampleRate = 48000;
            struct Variant { const char* name; int shape; float level; double referenceSubDb, referenceCarrierDb; };
            constexpr Variant variants[] { { "Sine-Off", 3, 0, 0, 0 }, { "Sine-Half", 3, .5f, -43.857838, -24.004794 },
                { "Sine-Full", 3, 1, -24.015352, -23.905688 }, { "Saw-Full", 0, 1, -24.823964, -30.843455 },
                { "Pulse-Full", 1, 1, -24.824807, -27.320412 } };
            for (const auto& variant : variants)
            {
                auto patch = synth;
                patch.values[osc1Shape] = static_cast<float> (variant.shape);
                patch.values[osc1SubLevel] = variant.level;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, patch), "set oscillator and sub level");
                const auto file = directory.getChildFile (juce::String ("Sub-") + variant.name + "-A4-halftrack.wav");
                ok (session.exportAudio (file, settings), "export sub-oscillator A4");
                const auto audio = read (file);
                check (audio.getNumSamples() == 384000 && audio.getMagnitude (0, 96000, 96000) > .001f, "sub-oscillator export is audible");
                constexpr double fundamental = 440.093941576;
                const double sub = windowedLevel (audio, 0, fundamental / 2, 96000, 192000);
                const double carrier = windowedLevel (audio, 0, fundamental, 96000, 192000);
                if (variant.level == 0) check (sub < 1e-8, "the sub is inaudible with its level at zero");
                else check (std::abs (20 * std::log10 (sub) - variant.referenceSubDb) < .003
                            && std::abs (20 * std::log10 (carrier) - variant.referenceCarrierDb) < .003,
                            "sub and carrier levels within 0.003 dB of the original " + juce::String (variant.name) + " export");
            }
            return 0;
        }
        if (shape == 1)
        {
            using namespace instruments::poly;
            synth.values[pulseModel] = 1;
            synth.values[filter24Model] = 1;
            synth.values[filter1CutoffHz] = 22000;
            synth.values[filter1Q] = .1f;
            settings.sampleRate = 48000;
            for (auto [name, position] : { std::pair { "Quarter", .25f }, { "Center", .5f }, { "ThreeQuarter", .75f } })
            {
                synth.values[osc1PulsePosition] = position;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, synth), "set pulse width");
                const auto file = directory.getChildFile ("Wave-Pulse-" + juce::String (name) + "-A4-halftrack.wav");
                ok (session.exportAudio (file, settings), "export eight-second pulse-width recording");
                const auto signal = read (file);
                check (signal.getNumSamples() == 8 * settings.sampleRate && signal.getMagnitude (0, 96000, 24000) > .001f,
                       "pulse width recording has the expected length and contains sustained signal");
            }
            return 0;
        }
        for (int sampleRate : { 48000, 44100 })
        {
            if (! pitchSweep && sampleRate != 48000) continue;
            settings.sampleRate = sampleRate;
            const auto name = pitchSweep ? (saw ? "Saw-Pitch-" : "Pitch-") + juce::String (sampleRate) + "-halftrack.wav"
                                        : juce::String (saw ? "Single-saw-halftrack.wav" : "Single-sine-halftrack.wav");
            const auto file = directory.getChildFile (name);
            ok (session.exportAudio (file, settings), "export eight-second stereo WAV");
            const auto signal = read (file);
            check (signal.getNumSamples() == 8 * sampleRate && signal.getMagnitude (0, 0, sampleRate / 5) == 0
                   && signal.getMagnitude (0, 31 * sampleRate / 4, sampleRate / 4) == 0, "fixture length and surrounding silence agree");
            for (size_t i = 0; i < (pitchSweep ? notes.size() : 1u); ++i)
            {
                const int start = static_cast<int> ((pitchSweep ? .5 + 1.25 * i : 2.) * sampleRate);
                check (signal.getMagnitude (0, start, sampleRate / 4) > .001f, "oscillator is audible in the note window");
            }
            std::cout << file.getFullPathName() << " (SHA-256 " << juce::SHA256 (file).toHexString() << ")" << std::endl;
        }
        if (! pitchSweep && ! saw)
        {
            auto floatSettings = settings;
            floatSettings.bitDepth = 32;
            ok (session.exportAudio (directory.getChildFile ("QuietFloat-halftrack.wav"), floatSettings), "export unclipped stock A4");
            struct Change { const char* name; const char* field; float value; };
            constexpr Change variants[] {
                { "Amplifier-level", "ampPathLevel", .7f }, { "AmpOff", "ampPathMode", 2.f },
                { "PanLeft", "ampPathPan", 0.f }, { "PanQuarter", "ampPathPan", .25f }, { "PanRight", "ampPathPan", 1.f },
                { "OscHalf", "osc1SourceLevel", .5f }, { "OscFull", "osc1SourceLevel", 1.f },
                { "VolumeHalf", "sourceMasterLevel", .5f }, { "VolumeFull", "sourceMasterLevel", 1.f },
                { "SustainHalf", "ampSustainSeconds", 10.36926651f }, { "SustainNine", "ampSustainSeconds", 401.00476074f }
            };
            for (const auto& variant : variants)
            {
                auto patch = synth;
                const auto field = effectParameterIndex (patch.kind, variant.field);
                check (field >= 0, "fixture control exists: " + juce::String (variant.field));
                patch.values[static_cast<size_t> (field)] = variant.value;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, patch), "isolate " + juce::String (variant.name));
                const auto file = directory.getChildFile ("Stage-" + juce::String (variant.name) + "-halftrack.wav");
                ok (session.exportAudio (file, settings), "export " + file.getFileName());
                const auto wave = read (file);
                const auto peak = std::max (wave.getMagnitude (0, 96000, 48000), wave.getMagnitude (1, 96000, 48000));
                check (juce::String (variant.name) == "AmpOff" ? peak == 0 : peak > .001f, "fixture outputs the expected signal state");
            }
            for (const auto& variant : std::array<std::pair<const char*, int>, 3> {{
                    { "Minimum", 1 }, { "Exponential", 1 }, { "Linear", 2 } }})
            {
                auto patch = synth;
                namespace poly = instruments::poly;
                patch.values[poly::ampContour] = static_cast<float> (variant.second);
                const bool minimum = juce::String (variant.first) == "Minimum";
                patch.values[poly::amp1Attack] = minimum ? .005f : .1261159629f;
                patch.values[poly::amp1Decay] = patch.values[poly::amp1Release] = minimum ? .005f : .2826312482f;
                patch.values[poly::amp1Sustain] = minimum ? 1.f : 44.8f * (1.0f / 127.0f);
                patch.values[poly::filter24Model] = 1;
                patch.values[poly::filter1CutoffHz] = 22000; patch.values[poly::filter1Q] = .1f;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, patch), "set envelope contour");
                const auto file = directory.getChildFile ("AmpEnvelope-" + juce::String (variant.first) + "-halftrack.wav");
                ok (session.exportAudio (file, settings), "export " + file.getFileName());
            }
            struct FilterTake { const char* name; int type; float hz, q; };
            constexpr FilterTake filterTakes[] {
                { "FilterBypass", 0, 22000.f, .1f }, { "FilterOpen", 2, 22000.f, .1f },
                { "FilterMid", 2, 833.7823486f, .1f }, { "FilterMidQ", 2, 833.7823486f, 3.5621593f }
            };
            for (const auto& take : filterTakes)
            {
                auto patch = synth;
                patch.values[instruments::poly::filterType] = static_cast<float> (take.type);
                patch.values[instruments::poly::filter24Model] = 1;
                patch.values[instruments::poly::filter1CutoffHz] = take.hz;
                patch.values[instruments::poly::filter1Q] = take.q;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, patch), "isolate " + juce::String (take.name));
                ok (session.exportAudio (directory.getChildFile (juce::String (take.name) + "-halftrack.wav"), settings),
                    "export filter response through the session");
            }
            for (const float pan : { .5f, .25f })
            {
                auto hot = synth;
                hot.values[instruments::poly::ampPathLevel] = 1;
                hot.values[instruments::poly::osc1SourceLevel] = 1;
                hot.values[instruments::poly::sourceMasterLevel] = 1;
                hot.values[instruments::poly::ampPathPan] = pan;
                ok (session.setNativeEffectSettings (session.snapshot().tracks.back().instrument.id, hot), "set matched hot oscillator, amplifier and master levels");
                const auto name = pan == .5f ? "Output-Hot-A4-halftrack.wav" : "Output-HotQuarter-A4-halftrack.wav";
                ok (session.exportAudio (directory.getChildFile (name), settings), "export " + juce::String (name));
                const auto floatName = pan == .5f ? "HotFloat-halftrack.wav" : "QuarterHotFloat-halftrack.wav";
                ok (session.exportAudio (directory.getChildFile (floatName), floatSettings), "export " + juce::String (floatName));
            }
        }
        return 0;
    }
    catch (const std::exception& e) { std::cerr << "Sine fixture failed: " << e.what() << std::endl; return 1; }
}

int runInstrumentsTests (const juce::File& artifacts)
{
    try
    {
        const auto root = artifacts.getChildFile ("instruments-" + juce::Uuid().toString()); ok (root.createDirectory(), "create fixtures");
        capturedSaw(); sawProject (root); capturedPulse(); capturedSubOscillators(); pulseProject (root);
        tests::amplifierClockSamples (check); tests::amplifierClockPlayback (check);
        check (testdata::hostedOutputMatchesCapture(), "stereo output gain, knee, gate and scalar tail match native captures");
        capturedOscillatorPeriods(); capturedSineWaves(); capturedVoiceAmplifier(); measuredOscillatorNotes(); polyTests(); unisonTests(); unisonLayoutEdits(); smartSlotMeasurements(); smartSlotPlayback();
        capturedNoiseSamples(); polyNoisePlayback(); capturedNoiseColorSteps(); polyNoiseColorEdits();
        check (testdata::amplifierEnvelopeEditsMatchCapture(), "55,656 output frames match the original during active timing, level and shape edits");
        check (testdata::amplifierEnvelopesMatchCapture(), "complete amplifier envelope graph agrees on 168,132 frames of notes, releases and re-triggers");
        normalizedNoiseColor(); noiseColorProject (root); capturedFilter24(); capturedSustain(); envelopeContours(); amplifierPlayback(); loudChord(); amplifierProject (root); capturedMonoNoteChanges(); monoPriorityPlayback();
        monoPriorityTransitions(); monoPriorityProject (root);
        fmTests(); drumTests(); wavetableTests(); engineTests (root);
        std::cout << "Instruments passed: " << root.getFullPathName() << std::endl; return 0;
    }
    catch (const std::exception& e) { std::cerr << "FAIL instruments: " << e.what() << std::endl; return 1; }
}
}
