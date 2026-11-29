#pragma once
#include "EffectProcessors.h"
#include "MonoKeyPriority.h"
#include "NoiseSource.h"
#include "OscillatorPitch.h"
#include "OscillatorSine.h"
#include "PolyFilter24.h"
#include "OscillatorPulse.h"
#include "Session.h"
#include "SmartVoicing.h"
#include "VoiceEnvelope.h"
#include "UnisonVoicing.h"
#include "VoiceAmplifierClock.h"
#include <array>
#include <cstdint>
#include <vector>

// Original native instruments. prepare() may allocate (shared wavetables are
// built once on the message thread); configure/note/render calls are bounded and
// allocation-free so the device plugin can call them from the audio callback.
namespace halftrack::instruments
{
namespace poly
{
enum : size_t { osc1Shape, osc1Octave, osc1Semitone, osc1Detune, osc1Level, osc1Width,
    osc2Shape, osc2Octave, osc2Semitone, osc2Detune, osc2Level, osc2Width, noiseLevel,
    filterType, cutoff, resonance, filterEnvelope, keyTracking, filterAttack, filterDecay, filterSustain, filterRelease,
    ampAttack, ampDecay, ampSustain, ampRelease, lfoShape, lfoRate, lfoPitch, lfoCutoff, lfoAmp,
    glide, voiceMode, unison, unisonDetune, velocityAmp, velocityCutoff, bendRange, volume, noiseColorHz, keyPriority,
    ampPathMode, ampPathLevel, ampPathPan, osc1Enabled, osc2Enabled, osc1SourceLevel, osc2SourceLevel, sourceMasterLevel, ampSustainTimed, ampSustainSeconds, filter24Model, filter1CutoffHz, filter1Q, sawModel,
    ampContour, amp1Attack, amp1Decay, amp1Sustain, amp1Release,
    pulseModel, osc1PulsePosition, osc2PulsePosition, osc1SubLevel, osc2SubLevel, count };
enum class AmpPathMode { legacyMix, on, off };
constexpr float stockAmpLevel = 0.474311769f;
constexpr float stockOscillatorLevel = 0.8062000275f;
constexpr float stockMasterLevel = 0.7047889829f;
}
namespace fm
{
// Operator o (A..D) uses indices o * 7 + { coarse, fine, level, attack, decay, sustain, release }.
enum : size_t { operatorStride = 7, algorithm = 28, feedback, filterType, cutoff, resonance, velocityLevel, bendRange, volume, voices, count };
}
namespace drums
{
// Pad p uses indices p * 4 + { tune, decay, tone, level }; pads play GM notes 36, 38, 39, 42, 46, 45, 48 and 49.
enum : size_t { padStride = 4, volume = 32, count };
constexpr std::array<int, 8> notes { 36, 38, 39, 42, 46, 45, 48, 49 };
}
namespace wavetable
{
// Oscillator o uses indices o * 6 + { table, position, octave, detune, level, spread }.
enum : size_t { oscillatorStride = 6, filterType = 12, cutoff, resonance, filterEnvelope, filterAttack, filterDecay, filterSustain, filterRelease,
    ampAttack, ampDecay, ampSustain, ampRelease, lfoRate, lfoPosition, lfoPitch, unison, unisonDetune, glide, voiceMode, velocityAmp, bendRange, volume, count };
constexpr int tableCount = 4, frames = 16, size = 1024, levels = 10;
}
namespace drumSampler
{
// Pad p uses indices p * 5 + { tune, length, level, pan, choke }; pad p plays note 36 + p.
enum : size_t { padStride = 5, tune = 0, length, level, pan, choke, volume = 80, count };
constexpr double cutFadeMs = 5; // A shortened pad fades out over this time before its cut.
constexpr int firstNote = 36;
}
namespace sampler
{
enum : size_t { mode, rootNote, transpose, detune, start, end, loop, loopStart, trigger, filterType, cutoff, resonance,
    ampAttack, ampDecay, ampSustain, ampRelease, voices, velocityAmp, bendRange, pan, volume, count };
}
// A decoded sample, immutable once published to the audio thread.
struct SampleData
{
    std::vector<float> left, right;
    double sampleRate = 48000;
    int frames() const noexcept { return static_cast<int> (left.size()); }
};

struct Envelope
{
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;
    double level = 0, attackStep = 1, decayCoefficient = 0, releaseCoefficient = 0, sustainLevel = 1;
    // Linear attack; decay and release reach -60 dB relative after their times.
    void configure (double attackMs, double decayMs, double sustain, double releaseMs, double rate) noexcept;
    void start() noexcept;
    void release() noexcept { if (stage != Stage::idle) stage = Stage::release; }
    void clear() noexcept { stage = Stage::idle; level = 0; }
    double tick() noexcept;
    bool active() const noexcept { return stage != Stage::idle; }
};

double polyBlep (double phase, double increment) noexcept;
// Shapes: 0 saw, 1 pulse, 2 triangle, 3 sine. Band-limited where discontinuous.
double oscillator (int shape, double phase, double increment, double width) noexcept;
// Phase-modulation operator wiring: bit m of modulators[a][o] means operator m modulates o.
struct Algorithm { std::array<uint8_t, 4> modulators; uint8_t carriers; };
extern const std::array<Algorithm, 11> fmAlgorithms;
const float* wavetableFrame (int table, int frame, int level) noexcept; // Shared, built by prepareWavetables().
void prepareWavetables();

class InstrumentDSP
{
public:
    static constexpr int maximumVoices = 32;
    void prepare (double sampleRate, Session::EffectKind);
    void configure (const Session::EffectSettings&) noexcept;
    void reset() noexcept;
    void noteOn (int channel, int note, float velocity) noexcept; // Channels 1-16.
    void noteOff (int channel, int note) noexcept;
    void controlChange (int channel, int controller, int value) noexcept;
    void pitchWheel (int channel, int value) noexcept;
    // Fades every sounding voice to silence over 5 ms, as a Drum Rack choke group does.
    void chokeAll() noexcept;
    void render (float* left, float* right, int samples) noexcept;
    // Sampler: the sample to play. A different sample silences voices playing the old one.
    void setSample (const SampleData*) noexcept;
    // Drum Sampler: the sample of one pad. A different sample silences that pad's voices.
    void setPadSample (int pad, const SampleData*) noexcept;
    int activeVoices() const noexcept;
private:
    struct Voice : SmartVoiceSlot
    {
        bool active = false;
        int polyLayers = 1;
        uint64_t age = 0;
        double velocity = 0, pitch = 60, targetPitch = 60;
        Envelope amp, filter;
        amplifier::ControlClock ampControls;
        SustainSegment polySustain;
        amplifier::VoiceEnvelope polyEnvelope;
        std::array<filter24::LowPass, 2> polyFilter;
        filter24::Coefficients polyFilterCoefficients {};
        float polyCutoff = 0, polyQ = 0;
        std::array<Envelope, 4> operators;
        std::array<double, 8> phases {};
        std::array<double, 4> feedback {};
        std::array<effects::StateVariable, 2> filters {};
        std::array<effects::StateVariable, 2> rightFilters {};
        uint32_t noise = 1;
        double time = 0, choke = 1, drumState = 0, drumState2 = 0, position = 0;
        double fade = 1, fadeStep = 0; // A choked voice fades by fadeStep per sample.
        int pad = -1;
        effects::Biquad drumFilter;
    };
    void start (Voice&, int channel, int note, double velocity, bool retrigger) noexcept;
    void release (Voice&) noexcept;
    void applyPolyMonoChange (const MonoKeyPriority::Change&) noexcept;
    Voice* allocate() noexcept;
    void renderVoice (Voice&, double& left, double& right) noexcept;
    void renderPoly (Voice&, double& left, double& right) noexcept;
    void renderFm (Voice&, double& left, double& right) noexcept;
    void renderDrum (Voice&, double& left, double& right) noexcept;
    void renderWavetable (Voice&, double& left, double& right) noexcept;
    void renderSampler (Voice&, double& left, double& right) noexcept;
    void renderDrumSampler (Voice&, double& left, double& right) noexcept;
    bool legatoMode() const noexcept;
    std::pair<double, double> sampleRegion() const noexcept;
    double bend (int channel) const noexcept;
    int voiceLimit() const noexcept;
    bool monophonic() const noexcept;
    Session::EffectKind kind = Session::EffectKind::polySynth;
    Session::EffectSettings settings;
    UnisonVoicing polyVoicing { 1, 1 };
    std::array<float, 2> polyBasePeriods {};
    float polyRateOctaves = 0;
    bool usePolyEnvelope = false;
    float polyAmpLevel = 1.0f, polyAmpPan = 0.5f;
    std::array<float, 2> polySourceGains { 1.0f, 1.0f }, polySubGains {};
    float polyMasterGain = 1.0f;
    bool polyFilterUpdate = false;
    filter24::Arithmetic polyFilterArithmetic = filter24::Arithmetic::tail;
    MonoKeyPriority polyKeys;
    MonoKeyPriority::Mode polyPriority = MonoKeyPriority::Mode::last;
    struct OscillatorSlot
    {
        vco::SineSource sine;
        vco::OscillatorEdges edges;
        vco::SawSource saw;
        vco::PulseSource pulse;
        vco::SourcePitchClock pitch;
        std::uint64_t lastFrame = 0;
        float sample = 0.0f;
    };
    struct PolySlot
    {
        noise::Source filter;
        noise::ColorRamp color;
        std::uint64_t lastFrame = 0;
        float sample = 0.0f;
        std::array<OscillatorSlot, 2> oscillators;
    };
    // The first 32 slots are the physical bank. Halftrack's three-layer option
    // has two extra banks because it supports all three layers on each of 32 keys.
    std::array<PolySlot, 3 * maximumVoices> polySlots;
    const vco::SawImpulseTable* sawTable = nullptr;
    PolySlot& polySlot (const Voice&, int layer) noexcept;
    float polyNoiseSample (PolySlot&, Voice&) noexcept;
    std::uint64_t polyFrame = 0;
    bool polyRenderStarted = false;
    const SampleData* sample = nullptr;
    std::array<const SampleData*, Session::drumPadCount> padSamples {};
    // Hermite read of a sample at a fractional frame; whole frames are exact.
    static double readSample (const SampleData&, bool right, double position) noexcept;
    double rate = 48000, glideCoefficient = 0, gain = 1;
    uint64_t clock = 0;
    uint32_t nextPolySerial = 1;
    uint32_t lfoSeed = 0x6d2b79f5u;
    effects::Lfo lfo;
    std::array<Voice, maximumVoices> voices;
    std::array<bool, 16> sustainPedal {};
    std::array<double, 16> wheel {};
    // Pitch bend sensitivity a channel's RPN 0 set, in semitones; negative where none did, which
    // keeps the device's Bend range. MPE playback sets 48 on each note's channel.
    std::array<double, 16> bendSensitivity {};
    std::array<int, 16> rpnMsb {}, rpnLsb {};
    // Last-note priority for the sampler and wavetable instrument.
    std::array<int, 16> keyStack {};
    std::array<int, 16> keyChannels {};
    std::array<double, 16> keyVelocities {};
    int keyCount = 0;
};
}
