#pragma once

#include "PcmDither.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <bitset>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace halftrack
{
// All public calls, including snapshots, belong on JUCE's message thread.
// Positions and lengths are seconds; pan is -1 (left) through +1 (right).
class Session final : public juce::ChangeBroadcaster
{
public:
    // The global launch grid, as the reference's: None, 8 Bars to 1 Bar, then 1/2 to 1/32 with the
    // triplets (launchQuantisations lists them in its menu's order). Later values keep the first ones' numbers.
    enum class LaunchQuantisation { none, beat, bar, eightBars, fourBars, twoBars, half, halfTriplet, quarterTriplet, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtysecond };
    // Record Quantization, as the reference's: the combined grids snap to the nearer straight or triplet point.
    enum class RecordQuantisation { none, quarter, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtysecond, eighthAndTriplet, sixteenthAndTriplet };
    enum class MonitorMode { off, automatic, on };
    enum class SendMode { pre, post };
    enum class ExportFormat { wav, aiff, flac };
    using ExportDither = halftrack::ExportDither;
    static constexpr double maximumExportRangeSeconds = 172800;
    struct AudioExportSettings
    {
        ExportFormat format = ExportFormat::wav;
        double sampleRate = 48000;
        int bitDepth = 24;
        double tailSeconds = 0;
        bool mono = false, normalizePeak = false;
        float peakCeilingDb = -1;
        // Exact [start, end) seconds, rounded to output frames. Requires zero tail.
        std::optional<juce::Range<double>> timeRange;
        bool stems = false; // Chosen in the export window: render every track to its own file with exportStems.
        // With stems, only these tracks and groups, each to its own file and without Master: the
        // reference's Selected Tracks Only, or a single track chosen by name. Empty renders them all.
        juce::StringArray stemTracks;
        // Export Video: also a QuickTime movie beside the audio (its name with .mov), of the picture of
        // the video clip under the export's start for the exported time, with the exported sound. An
        // existing movie there is kept unless replaceVideo says to replace it.
        bool video = false, replaceVideo = false;
        ExportDither dither = ExportDither::none;
    };
    // A Follow Action's choices, in the reference's chooser order (static reading of its code; see the follow actions contract).
    enum class FollowAction { noAction, stop, again, previous, next, first, last, any, other, jump };
    // A track's side of the crossfader; unassigned tracks ignore it.
    enum class CrossfadeAssign { none, a, b };
    // The crossfader's curves, the reference's seven in its context menu's order (its manual, section
    // 18.5); Constant Power is its default.
    enum class CrossfadeCurve { dipped, intermediate, constantPower, slowFade, slowCut, fastCut, transition };
    // Clip launch behaviour on press/release of its launch button.
    enum class LaunchMode { trigger, gate, toggle, repeat };
    // Per-clip launch grid; global follows the project setting.
    // A clip's launch grid: Global, then the reference's choices (clipQuantisations gives its menu's order).
    enum class ClipQuantisation { global, none, eightBars, fourBars, twoBars, bar, half, quarter, eighth, sixteenth, thirtysecond, halfTriplet, quarterTriplet, eighthTriplet, sixteenthTriplet };
    struct LaunchSettings
    {
        LaunchMode mode = LaunchMode::trigger;
        ClipQuantisation quantisation = ClipQuantisation::global;
        bool legato = false; // Start in phase with the clip already playing on the track.
        // Velocity, 0 to 1 (shown as a percentage): how much a launching note's velocity sets the
        // clip's volume, as the reference's Velocity Amount does (static reading of its code). A
        // launch blends its velocity v (a note's over 127; 1 for any other launch) with it into
        // f = v x amount + 1 - amount, which scales an audio clip's gain position along the
        // reference's clip gain scale (-70 to +24 dB) and a MIDI clip's note-on velocities (never
        // below 1), from that launch until the next.
        float velocityAmount = 0;
        bool operator== (const LaunchSettings&) const = default;
    };
    // A clip's or scene's Follow Action, as the reference's, with its defaults (static reading; see the follow actions
    // contract). When it starts, a clip or scene draws action A or B by their chances and, at its time, plays what that
    // action picks in its group (followactions::target).
    struct FollowSettings
    {
        bool enabled = false;  // The Follow Action switch; off, a clip or scene plays on.
        double timeBeats = 4;  // Follow Action Time, from where it started: a quarter beat to followactions::maximumTime.
        // Linked, a clip's time is its end, or the end of its multiplier's passes round its loop, and a scene's is its
        // longest clip's; unlinked, both use the time.
        bool linked = true;
        int multiplier = 1;
        FollowAction actionA = FollowAction::next, actionB = FollowAction::noAction;
        float chanceA = 100, chanceB = 0; // Percentages, used as weights; editing one sets the other (followactions::coupled).
        int jumpA = 1, jumpB = 1;         // Jump's scene: a row from 0, or -1 for none, which stops.
        bool operator== (const FollowSettings&) const = default;
    };
    struct SynthSettings
    {
        float cutoffHz = 5000, resonance = 0.15f, attackSeconds = 0.01f, decaySeconds = 0.12f;
        float sustain = 0.65f, releaseSeconds = 0.25f, level = 0.15f, pulseWidth = 1.0f;
        int waveform = 0; // 0 = saw, 1 = pulse (default square), 2 = sine, 3 = white noise.
    };
    struct UtilitySettings
    {
        enum class Channel { stereo, left, right, swap };
        float gainDb = 0, balance = 0, width = 1, midSide = 0, bassFrequency = 120;
        Channel channel = Channel::stereo;
        bool midSideMode = false, invertLeft = false, invertRight = false, mono = false;
        bool bassMono = false, bassAudition = false, mute = false, dcFilter = false;
        bool operator== (const UtilitySettings&) const = default;
    };
    // Appended kinds keep their persisted integer value; never reorder.
    enum class EffectKind { equalizer, compressor, delay, reverb, bitcrusher, gate, limiter,
        saturator, overdrive, autoFilter, autoPan, chorus, phaser, flanger, eqThree, glueCompressor, frequencyShifter,
        // MIDI effects process notes before a MIDI track's instrument.
        arpeggiator, chord, scale, pitch, velocity, random, noteLength,
        // Instruments replace a MIDI track's built-in synthesizer through setTrackInstrument.
        polySynth, fmSynth, drumKit, wavetableSynth, sampler, drumSampler,
        // Racks hold parallel chains of devices. Instrument and Drum Racks are instruments; a MIDI
        // Effect Rack is a MIDI effect; an Audio Effect Rack is an audio device.
        instrumentRack, audioEffectRack, midiEffectRack, drumRack,
        // Devices added after the racks.
        channelEq, tuner, spectrum, pedal, beatRepeat, filterDelay, erosion, resonators, vinylDistortion, ccControl, alignDelay, dynamicTube, noteEcho, midiMonitor };
    // Every persisted kind, racks included. Devices added after the racks follow them, so loop over
    // all kinds and skip racks rather than assuming plain devices come first.
    static constexpr int deviceKindCount = 48;
    static constexpr bool isRackKind (EffectKind kind) noexcept
    { return kind == EffectKind::instrumentRack || kind == EffectKind::audioEffectRack || kind == EffectKind::midiEffectRack || kind == EffectKind::drumRack; }
    static constexpr int drumPadCount = 16; // Drum Sampler pads play notes 36 (C1) to 51.
    // A rack's EffectSettings hold its macros (0-127) and then its chain selector (0-127), so the
    // ordinary device commands set and automate them.
    static constexpr int rackMacroCount = 16, rackChainSelector = 16;
    static constexpr int maximumRackChains = 128, maximumRackReturns = 6, maximumChainDevices = 32, maximumMacroMappings = 256;
    // A zone passes values from low to high. Values below fadeLow or above fadeHigh are inside its
    // fade ranges, which fall linearly to the zone's edges.
    struct RackZone
    {
        int low = 0, high = 127, fadeLow = 0, fadeHigh = 127;
        bool operator== (const RackZone&) const = default;
    };
    struct RackChainSettings
    {
        juce::String name;
        float volumeDb = 0, pan = 0; // -100 dB is silence; pan uses the track mixer's law.
        bool active = true, solo = false; // Active is the chain activator.
        RackZone key, velocity { 1, 127, 1, 127 }, select { 0, 0, 0, 0 };
        int receiveNote = 36; // Drum Rack chains: the pad's note, or -1 for All Notes.
        int playNote = 60;    // Drum Rack chains: the note the chain's devices receive.
        int chokeGroup = 0;   // Drum Rack chains: 0 for none, or 1 to 16.
        // Drum Rack chains: post-fader sends to the rack's return chains, -100 dB for off.
        std::array<float, maximumRackReturns> sendsDb { -100, -100, -100, -100, -100, -100 };
        bool operator== (const RackChainSettings&) const = default;
    };
    // A macro drives one target between minimum and maximum, in the target's own units; a minimum
    // above the maximum inverts it. The target is a device inside the rack and one of its controls,
    // a chain (parameter 0 volume, 1 pan, 2 to 7 its sends) or the rack itself (its chain selector).
    struct MacroMapping
    {
        int macro = 0;
        juce::String targetId;
        int parameter = 0;
        float minimum = 0, maximum = 1;
        bool operator== (const MacroMapping&) const = default;
    };
    // A rack's macro variation, after the reference's (its manual, section 25.7.3): a stored state of
    // its sixteen macros, which launching gives back to them.
    struct MacroVariation
    {
        juce::String name;
        std::array<float, rackMacroCount> values {};
        bool operator== (const MacroVariation&) const = default;
    };
    static constexpr int maximumMacroVariations = 128;
    struct RackChainInfo;
    struct EffectSettings
    {
        EffectKind kind = EffectKind::equalizer;
        std::array<float, 128> values {};
        float tempoBpm = 120; // Derived project tempo, never a separate stored device setting.
        bool operator== (const EffectSettings&) const = default;
    };
    // A mixer's automatable controls. The split pans belong to track and group mixers, and sound in
    // Split Stereo pan mode (see setPanMode); the Main has volume and pan.
    enum class AutomationTarget { volume, pan, leftSplitPan, rightSplitPan };
    struct AutomationPoint
    {
        double beat = 0;
        float value = 0; // Decibels for volume, -1..1 for the pans.
        // The shape of the segment to the next point, as the engine plays it: 0 straight, otherwise a
        // curve, -0.5 to 0.5 bowing it (positive changing late), and beyond to ±1 bowing it further
        // with its ends held.
        float curve = 0;
        bool operator== (const AutomationPoint&) const = default;
    };
    // The value a segment reaches part way along it (0 to 1), in the lane's 0-1 proportions, as the
    // engine plays its curve.
    static float curveProportion (float from, float to, float curve, double along);
    struct AutomationLane
    {
        bool enabled = true;
        std::vector<AutomationPoint> points;
        bool operator== (const AutomationLane&) const = default;
    };
    // A send to a return track: its level, from -100 (Off) to 0 dB, and its automation in the same
    // decibels (see setSendAutomation).
    struct SendInfo { juce::String returnTrackId; float gainDb = -100.0f; AutomationLane automation; };
    // Clip envelopes, after the reference's: while a clip plays it changes a control of its track's
    // mixer or of a device on that track. Modulation moves the control from its value: volume as a
    // fraction (0-1) of the fader position, pan by -1 to +1, a device control by -1 to +1 halves of
    // its range. Automation, for Session clips only, sets the control in its own units (decibels,
    // pan, a native control's units or a plug-in's 0-1). Points are beats from the clip's content
    // start. A linked envelope follows the clip and its loop; an unlinked one loops on its own
    // length from the clip's start.
    enum class EnvelopeMode { modulation, automation };
    struct EnvelopeTarget
    {
        juce::String pluginId; // Empty for the track's mixer.
        int parameter = 0;     // The mixer's 0 volume or 1 pan, a native control or a plug-in parameter index.
        bool operator== (const EnvelopeTarget&) const = default;
    };
    struct ClipEnvelope
    {
        EnvelopeTarget target;
        EnvelopeMode mode = EnvelopeMode::modulation;
        std::vector<AutomationPoint> points;
        bool unlinked = false;
        double loopBeats = 4; // An unlinked envelope's loop, 1 to 1024 beats.
        bool operator== (const ClipEnvelope&) const = default;
    };
    // Coordinate mapping matches native interpolation, including the volume law.
    static float automationValueToProportion (AutomationTarget, float value);
    static float automationProportionToValue (AutomationTarget, float proportion);
    // A send's knob position, 0 to 1, for a level in decibels (-100 for Off), and back, along the send law.
    static float sendValueToProportion (float decibels);
    static float sendProportionToValue (float proportion);
    // A pan as the reference shows it (static reading of its pan formatter): C within 0.01 of the
    // centre, otherwise 1 to 50 L or R, rounded. panFromText reads such text back, or a bare number
    // as R, and C as the centre.
    static juce::String panText (float pan);
    static float panFromText (const juce::String&);
    // A level control's travel in decibels, as the reference's faders and knobs move: the position
    // along its volume law (to +6 dB) or its send law (to 0 dB). Silence, at the bottom, reads as
    // `silence`: -100, or the cue volume's -70.
    static juce::NormalisableRange<double> levelRange (bool send, double silence = -100);
    enum class NoteTransform { quantizeStarts, quantizeEnds, reverse, invertPitch, legato, halfTime, doubleTime, fixedLength };
    // Note tools after the reference's transformation and generative tools; settings follow each
    // tool's field table in NoteTools.h. Appended tools keep their value; never reorder.
    enum class NoteTool { strum, chop, span, recombine, velocityShaper, arpeggiate, ornament, connect, euclidean, seed, fitToScale, quantize,
                          rhythm, shape, stacks, timeWarp };
    static constexpr int noteToolCount = 16;
    // A Stacks chord, as the reference's (static reading; see the MIDI tools contract): a rule of the chord bank, its
    // root as a degree of the clip's scale (or of the chromatic scale) and an octave from -2 to 8, an inversion, and
    // its length and place in eighths of its share of the time range.
    struct StacksChord
    {
        int rule = 0, degree = 0, octave = 3, inversion = 0;
        double duration = 1, offset = 0;
        bool operator== (const StacksChord&) const = default;
    };
    static constexpr int maximumStacksChords = 16;
    struct NoteToolSettings
    {
        NoteTool tool = NoteTool::strum;
        std::array<double, 16> values {};
        std::vector<StacksChord> chords; // Stacks' chords, in order.
        std::vector<float> levels;       // Shape's drawn contour, 21 levels from 0 to 1, while its preset is User.
        // Rhythm's and Shape's random draws, as the reference seeds them; the interface draws a new seed each time
        // it applies them.
        std::uint32_t seed = 1;
        bool operator== (const NoteToolSettings&) const = default;
    };
    // MPE, after the reference's: a note's own pitch bend in semitones (-48 to 48), slide (CC 74)
    // and pressure (both 0-1), each a curve of points at beats from the note's start, ramping
    // between them and holding the last. A clip with any plays as MPE: each note on its own
    // channel, with a pitch bend range of 48 semitones there.
    enum class NoteExpression { pitchBend, slide, pressure };
    struct ExpressionPoint { double beat = 0; float value = 0; bool operator== (const ExpressionPoint&) const = default; };
    struct MidiNoteInfo
    {
        juce::String id;
        int pitch = 60;
        double startBeat = 0, lengthBeats = 1;
        float velocity = 0.8f;
        bool active = true;
        float chance = 1;      // The probability the note plays on each pass of its clip, 0 to 1.
        int velocityRange = 0; // Each pass adds a random velocity between 0 and this, -127 to 127.
        std::vector<ExpressionPoint> pitchBend, slide, pressure;
        int releaseVelocity = 0; // Its note-off's velocity, 0 to 127, as the reference's Release Velocity lane edits it.
        // Its probability group (empty for none; see groupMidiNotes), and whether the group plays one of
        // its notes on a pass rather than all of them.
        juce::String chanceGroup;
        bool playOne = false;
    };
    // MIDI controller lanes in a clip: CC numbers 0-119, plus pitch bend and channel pressure.
    // Each point's value holds until the next point (step playback).
    static constexpr int pitchBendLane = 128, channelPressureLane = 129;
    struct ControllerPoint
    {
        double beat = 0; // From the clip start.
        int value = 0;   // 0-127, or -8192 to 8191 for pitch bend.
        bool operator== (const ControllerPoint&) const = default;
    };
    struct ControllerLane
    {
        int controller = 0;
        std::vector<ControllerPoint> points;
        bool operator== (const ControllerLane&) const = default;
    };
    // A clip's scale: the piano roll highlights its notes and Fit to Scale moves notes into it.
    // Project mode numbers are append-only. The chooser displays those same IDs in musical menu order.
    static constexpr int scaleModeCount = 35;
    static constexpr std::array<int, scaleModeCount> scaleMenuOrder {
        0, 1, 2, 5, 4, 3, 6, 12, 13, 14, 11, 10, 9, 7, 16, 17, 15, 8,
        18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34 };
    struct ScaleSettings
    {
        bool enabled = false;
        int root = 0; // Pitch class, 0 = C.
        int mode = 0; // Index into scaleModeName / scaleIntervals.
        bool operator== (const ScaleSettings&) const = default;
    };
    static const char* scaleModeName (int mode) noexcept;
    static uint16_t scaleIntervals (int mode) noexcept; // Bit n set when the scale holds n semitones above its root.
    // Where Rhythm, Shape, Stacks and Time Warp work in a MIDI clip, as the reference's tools see it (static reading):
    // the time range in content beats, the clip's scale while its Scale Mode is on, and the keys a Drum Rack on its
    // track has pads for (every key for a chain receiving All Notes).
    struct NoteToolContext
    {
        double start = 0, end = 4;
        std::optional<ScaleSettings> scale;
        std::optional<std::bitset<128>> drumKeys;
    };
    static bool inScale (const ScaleSettings&, int pitch) noexcept; // Every pitch is in a disabled scale.
    static int fitToScale (const ScaleSettings&, int pitch) noexcept; // The nearest scale pitch; ties go down.
    // The groove pool. A groove is a pattern of note timings and velocities measured against its Base
    // grid; MIDI clips that use one play their notes moved and accented by it without being changed,
    // until the groove is committed. Bases are appended only; never reorder.
    enum class GrooveBase { quarter, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtySecond };
    static constexpr int grooveBaseCount = 6, maximumGrooveEvents = 4096, maximumGrooves = 256;
    static constexpr float maximumGrooveAmount = 130;
    struct GrooveEvent
    {
        double beat = 0;      // From the groove's start.
        float velocity = 127; // 1-127.
        bool operator== (const GrooveEvent&) const = default;
    };
    struct GrooveInfo
    {
        juce::String id, name;
        GrooveBase base = GrooveBase::sixteenth;
        double lengthBeats = 4; // The pattern repeats every lengthBeats (1/960 to 1024 beats).
        // Percentages: Quantize, Timing and Random 0-100, Velocity -100 to 100.
        float quantize = 0, timing = 100, random = 0, velocity = 0;
        std::vector<GrooveEvent> events; // Ordered by beat, inside [0, lengthBeats).
        bool operator== (const GrooveInfo&) const = default;
    };
    // Halftrack's own generated grooves (swing at several amounts); their ids are empty.
    static std::vector<GrooveInfo> grooveLibrary();
    // Reads a groove file in the reference's .agr format (plain or gzip XML) for addGroove; its id is empty.
    static juce::Result readGrooveFile (const juce::File&, GrooveInfo&);
    static const char* grooveBaseName (GrooveBase) noexcept;
    // Smoothstep (3x^2 - 2x^3) is the shape of the reference's default fades.
    enum class FadeCurve { linear = 1, convex, concave, sCurve, smoothstep };
    // Warped audio follows the project tempo; its length is fixed in beats. The stretching modes keep
    // its pitch; Re-Pitch plays it faster or slower, so its pitch follows the tempo. Stretch is the
    // reference's Complex and Efficient a cheaper Complex; Beats, Tones, Texture and Complex Pro
    // follow its other modes. Beats plays the segments between transients each at its own speed,
    // Tones and Texture stretch in grains, and Complex Pro keeps formants when transposed.
    enum class WarpMode { off, stretch, efficient, repitch, beats, tones, texture, complexPro };
    // What a Beats segment plays once its audio runs out before the next transient.
    enum class TransientLoop { off, forward, backAndForth };
    struct WarpSettings
    {
        WarpMode mode = WarpMode::off;
        double bpm = 120; // The source's own tempo.
        // Each mode's own settings; the others keep their defaults.
        TransientLoop transientLoop = TransientLoop::off; // Beats.
        float transientEnvelope = 100;                    // Beats, 0-100: below 100 each segment fades out.
        float grainSize = 0;                              // Tones and Texture, 1-100, or 0 for the mode's default (30, 65).
        float flux = 0;                                   // Texture, 0-100: how far grains wander.
        float formants = 100;                             // Complex Pro, 0-100%: how much of the formants stay when transposed.
        bool operator== (const WarpSettings&) const = default;
    };
    // A warp marker pins a point of a warped clip's source to a beat, counted from the source's start
    // at the clip's own tempo. Between markers the audio stretches to fit; before the first it runs
    // from the source's start, and after the last it keeps the clip's tempo.
    struct WarpMarker { double sourceSeconds = 0, beat = 0; bool operator== (const WarpMarker&) const = default; };
    // Tempo guess for a source from its length: whole 4/4 bars, doubled or halved into 80-160 BPM.
    // Auto-Warp Long Samples instead finds a long sample's tempo in its content when it can.
    static double estimateClipTempo (double sourceSeconds);
    struct AudioClipSettings
    {
        float gainDb = 0;
        double fadeInSeconds = 0, fadeOutSeconds = 0;
        FadeCurve fadeInCurve = FadeCurve::linear, fadeOutCurve = FadeCurve::linear;
        // Transposition of a clip warped in a stretching mode, keeping its speed: -48 to 48
        // semitones and -50 to 50 cents.
        int transposeSemitones = 0;
        float detuneCents = 0;
        // Default edge fades, after the reference's Create Fades on Clip Edges: 4 ms smoothstep
        // fades, shown above as their lengths; two touching clips' default edges crossfade. Setting
        // a length or curve of an edge makes it an ordinary fade, and setting the flag again makes it
        // the default. Arrangement clips only.
        bool defaultFadeIn = false, defaultFadeOut = false;
        bool operator== (const AudioClipSettings&) const = default;
    };
    // A MIDI or warped audio clip's loop, in the beats of its content, after the reference's Loop
    // switch with its Position and Length.
    // An editing grid, after the reference's: the Arrangement's, and each clip's own for its editor. Its steps form one ladder: 512 bars,
    // 256, ... 1 bar, then the note values 1/2, 1/4, ... 1/16384. Fixed, the step is one of them;
    // adaptive, it is the one closest to `intervalPixels` wide at the zoom on a log scale, never
    // with lines closer than 8 pixels nor as long as half the view. A tuplet step is 2/n of a note
    // value's length; bars take none. Saved with the project, outside the undo history, as the
    // reference saves its grid with the Set.
    struct EditGrid
    {
        bool fixed = false;
        int numerator = 1, denominator = 16; // A note value 1/d, or with denominator 1 a number of bars.
        int intervalPixels = 20;             // Adaptive line spacing.
        int tuplet = 2;                      // 2 plain, 3 triplet, 5 quintuplet, 7 septuplet.
        bool snap = true;
        bool operator== (const EditGrid&) const = default;
    };
    struct GridValue
    {
        int numerator = 1, denominator = 16;
        bool bars() const noexcept { return denominator == 1; }
        bool operator== (const GridValue&) const = default;
    };
    struct ClipLoop { bool on = false; double start = 0, length = 0; bool operator== (const ClipLoop&) const = default; };
    struct ClipInfo
    {
        juce::String id, name;
        juce::Colour colour; // Its own colour, or its track's while it has none.
        double start = 0, length = 0, sourceOffset = 0;
        juce::File file;
        bool isMidi = false, isAudio = false, canEditAudioRange = false, canEditAudioFades = false;
        bool reversed = false, canReverse = false, canEditMidiClip = false, active = true;
        double sourceLength = 0;
        AudioClipSettings audio;
        WarpSettings warp;
        bool canWarp = false;
        FollowSettings follow;
        LaunchSettings launch;
        double startBeat = 0, lengthBeats = 0;
        std::vector<MidiNoteInfo> notes;
        std::vector<ControllerLane> controllers; // Lanes with points, by controller number.
        ScaleSettings scale;
        juce::String grooveId; // The pool groove a MIDI clip plays with; empty for None.
        // The take lane a main-lane clip was comped or recorded from; empty for others.
        juce::String compSource;
        juce::String infoText; // Its own info text, from Edit Info Text; empty for none.
        std::vector<WarpMarker> warpMarkers; // A warped audio clip's markers, in order.
        // MIDI and warped audio clips: the beat of their content heard at the clip's start (the
        // start marker) and their loop. Unlooped, the loop gives the content the clip plays.
        bool canLoop = false;
        double contentStartBeat = 0;
        ClipLoop loop;
        std::vector<ClipEnvelope> envelopes; // Envelopes with points, in the order they were added.
        bool mediaMissing = false; // An audio clip whose file is not on disk plays silence.
        // A video clip: an audio clip holding a movie's sound, whose picture plays with it.
        juce::File videoFile;
        EditGrid grid; // Its editor's grid.
    };
    // A locator; songStart while it is the song's start (see setLocatorSongStart).
    struct LocatorInfo { juce::String id, name; double position = 0; bool songStart = false; };
    // The project meter. Beats are quarter notes at every meter, so a bar is numerator x 4 / denominator beats.
    struct TimeSignature
    {
        int numerator = 4, denominator = 4;
        double beatsPerBar() const noexcept { return numerator * 4.0 / denominator; }
        bool operator== (const TimeSignature&) const = default;
    };
    // A time signature marker, as the reference's: from its beat the bars are of its meter, the first
    // of them starting there. One that falls inside a bar leaves that bar short, a fragmentary bar.
    struct TimeSignatureChange
    {
        double beat = 0;
        TimeSignature meter;
        bool operator== (const TimeSignatureChange&) const = default;
    };
    // The bar a beat is in, counted from 0 at the project's start: its start and length in beats,
    // its meter, and whether a marker after it cuts it short.
    struct BarInfo
    {
        int number = 0;
        double start = 0, length = 4;
        TimeSignature meter;
        bool fragmentary = false;
    };
    // Bars through time signature markers (in beat order, the first at beat 0), as playback counts them.
    static BarInfo barAt (const std::vector<TimeSignatureChange>&, double beat);
    static double barStart (const std::vector<TimeSignatureChange>&, int bar);
    // A scene's tempo and meter, when set, become the project's as the scene launches.
    struct SceneInfo
    {
        juce::String id, name;
        std::optional<double> tempo;
        std::optional<TimeSignature> timeSignature;
        juce::String infoText; // Its own info text, from Edit Info Text; empty for none.
        juce::Colour colour;   // Its own colour, or transparent for none.
        FollowSettings follow; // Its Follow Action; it launches the scene its action picks.
        bool hasClips = false; // A clip in some track's slot on its row; only such scenes are in a Follow Action group.
        bool automaticName = false; // The grid shows a generated scene by its current row number.
    };
    struct SlotInfo
    {
        juce::String id;
        bool hasClip = false, playing = false, queued = false, stopQueued = false;
        bool recording = false; // A Session recording is capturing into this empty slot.
        bool stopButton = true; // Empty, launching it (or its scene) stops its track; without one the track plays on.
        bool overdubbing = false; // Session Record is adding the notes played to this MIDI clip.
        ClipInfo clip;
        double playPositionBeats = -1;
    };
    // Where another track's audio is taken: before its devices, after them, or after its mixer.
    enum class InputTap { preFX, postFX, postMixer };
    // A hosted plug-in's sidechain, as in the reference: a plug-in with an auxiliary audio input
    // hears another track's audio there, at its Pre FX, Post FX (the default) or Post Mixer tap,
    // while the sidechain is on. The source is not heard through the plug-in's track.
    struct SidechainSettings
    {
        bool on = false;
        juce::String sourceTrackId;
        InputTap tap = InputTap::postFX;
        bool operator== (const SidechainSettings&) const = default;
    };
    struct PluginInfo
    {
        juce::String id, name;
        bool enabled = true, isUtility = false;
        // An external plug-in that could not be loaded stays as a placeholder: it keeps its saved
        // state, passes audio through and saves unchanged. `loadError` says why.
        bool missing = false;
        juce::String loadError;
        UtilitySettings utility;
        bool isNativeEffect = false;
        bool isInstrument = false; // A hosted plug-in playing as its MIDI track's instrument.
        EffectSettings effect;
        juce::File sample; // A Sampler instrument's loaded sample, if any.
        std::vector<juce::File> padSamples; // A Drum Sampler's sample per pad (empty files for empty pads).
        // Arrangement automation of native device controls, in the controls' own units.
        struct ControlAutomation { int parameter = 0; AutomationLane lane; bool operator== (const ControlAutomation&) const = default; };
        std::vector<ControlAutomation> automation;
        // A hosted plug-in's configured parameters (see setPluginConfiguration), by index in pluginParameters.
        std::vector<int> configured;
        // A loaded hosted plug-in's audio buses as channel counts: its main bus first, then any
        // auxiliary inputs (sidechains) and outputs.
        std::vector<int> inputBuses, outputBuses;
        bool canSidechain = false; // It has an auxiliary input.
        SidechainSettings sidechain;
        // Racks: chains in order, a Drum Rack's return chains and the macro mappings.
        bool isRack = false;
        bool compareB = false; // A built-in device showing its B state (see switchDeviceCompareState).
        int visibleMacros = 8;
        std::array<juce::String, rackMacroCount> macroNames; // Names given to macros; empty for automatic names.
        std::vector<RackChainInfo> chains, returns;
        std::vector<MacroMapping> mappings;
        // Its macro variations, and the macros a launched variation or Rand leaves as they are.
        std::vector<MacroVariation> variations;
        std::array<bool, rackMacroCount> excludedFromVariations {}, excludedFromRandomization {};
    };
    struct RackChainInfo
    {
        juce::String id;
        RackChainSettings settings;
        std::vector<PluginInfo> devices; // MIDI effects, then at most one instrument, then audio effects.
    };
    // A take lane: recorded or added takes kept below a track's main lane, as in the reference's
    // comping. Take lane clips do not play; comping copies a range of a lane into the main lane.
    struct TakeLaneInfo { juce::String id, name; std::vector<ClipInfo> clips; int height = 0; }; // A height of 0 is the usual one.
    // A track's or group's output ("Audio To"): Master, Sends Only, or another audio track, whose devices
    // and mixer then play it as if it were that track's input.
    // A MIDI track without an instrument plays its MIDI to a MIDI port instead ("MIDI To"), on one channel.
    // external plays to one of the audio device's outputs (the reference's Audio To Ext. Out),
    // bypassing the master. group plays into the group the track or group is in, the default there,
    // which the reference names after the group; any other output leaves the group.
    enum class OutputKind { master, sendsOnly, track, midiPort, external, group };
    struct TrackOutput
    {
        OutputKind kind = OutputKind::master;
        juce::String trackId;
        juce::String port;   // midiPort: the MIDI output port's name; external: the audio output's name.
        int midiChannel = 1; // midiPort: 1-16.
        bool operator== (const TrackOutput&) const = default;
    };
    struct TrackInfo
    {
        // The name shown: the user's name, or an automatic one as the reference's (see renameTrack).
        // userName is empty while the name is automatic. numberLabel is what the reference's activator
        // shows: the track's number (groups counted, as in automatic names), or a return's letter.
        juce::String id, name, userName, numberLabel;
        juce::Colour colour;
        juce::String infoText; // Its own info text, from Edit Info Text; empty for none.
        float gainDb = 0, pan = 0, peakL = 0, peakR = 0;
        bool splitPan = false; // Split Stereo pan mode, with these pans of the left and right channels.
        float leftSplitPan = -1, rightSplitPan = 1;
        bool mute = false, solo = false, armed = false, isMidi = false, isReturn = false;
        int inputChannel = 0; // A MIDI track's MIDI From channel, 1 to 16; 0 for All Channels.
        bool frozen = false; // Plays a render of its clips and devices; devices and clips are locked.
        int height = 0;      // Its Arrangement height in pixels, or 0 for the default.
        int sessionWidth = 0; // Its Session column's width in pixels, or 0 for the default.
        bool folded = false; // Folded in the Arrangement to its header strip.
        CrossfadeAssign crossfade = CrossfadeAssign::none;
        double delayMs = 0; // Track Delay: positive plays later, negative earlier.
        // Its unit: kept in samples, it stays that many samples at any rate; delayMs then follows the rate.
        bool delayInSamples = false;
        double delaySamples = 0;
        SendMode sendMode = SendMode::post;
        std::vector<SendInfo> sends;
        SynthSettings synth;
        AutomationLane volumeAutomation, panAutomation, leftSplitAutomation, rightSplitAutomation;
        std::vector<TakeLaneInfo> takeLanes; // Top to bottom.
        juce::String auditionLane; // The take lane playing in place of the main lane, if any.
        TrackOutput output;
        MonitorMode monitor = MonitorMode::off;
        juce::String inputName;
        juce::String inputTrackId; // When the input is another track's output (Audio From a track), that track.
        InputTap inputTap = InputTap::postMixer;
        std::vector<ClipInfo> clips;
        std::vector<PluginInfo> plugins; // MIDI effects, then audio devices; never the instrument.
        PluginInfo instrument;           // isNativeEffect when a native instrument replaces the built-in synth.
        bool hasInstrument = false;      // A MIDI track with an instrument, built in, native or hosted; MIDI tracks can have none.
        std::vector<SlotInfo> slots;
        bool launcherActive = false;
        juce::String groupId; // Empty for ungrouped tracks.
        juce::String linkId;  // The tracks sharing it are linked for editing; empty when unlinked.
        bool autoArmed = false; // Armed by Auto-Arm because it is selected, rather than by hand.
    };
    // A group sums its member tracks through its own mixer, like a bus.
    struct GroupInfo
    {
        juce::String id, name, userName, numberLabel; // As TrackInfo's.
        juce::Colour colour;
        juce::String infoText; // As TrackInfo's.
        float gainDb = 0, pan = 0, peakL = 0, peakR = 0;
        bool splitPan = false; // As TrackInfo's.
        float leftSplitPan = -1, rightSplitPan = 1;
        bool mute = false, solo = false, folded = false;
        int sessionWidth = 0; // Its Session column's width in pixels, or 0 for the default.
        juce::String parentId;       // The group it is inside, if any.
        juce::StringArray memberIds; // Its own tracks, in order; groups inside it name it as their parent.
        // Where its header is: before Snapshot::tracks[position], or after every track at tracks.size().
        // An empty group has a place too.
        int position = 0;
        std::vector<PluginInfo> plugins; // Its audio devices, in chain order.
        std::vector<SendInfo> sends;     // One per return, as a track's.
        AutomationLane volumeAutomation, panAutomation, leftSplitAutomation, rightSplitAutomation; // As a track's.
        TrackOutput output; // Its Audio To, as a track's.
        // Its Track Delay, as a track's (see setTrackDelay, which takes a group's id).
        double delayMs = 0;
        bool delayInSamples = false;
        double delaySamples = 0;
    };
    // A point on the tempo map: the tempo ramps linearly from each point to the next and holds after the last.
    struct TempoPoint
    {
        double beat = 0, bpm = 120;
        bool operator== (const TempoPoint&) const = default;
    };
    // The metronome's sound, after the reference's Sound choices (Classic by default).
    enum class MetronomeSound { classic, click, wood };
    static constexpr int metronomeSoundCount = 3;
    static juce::String metronomeSoundName (MetronomeSound);
    // The metronome's Rhythm choices, in the reference's order, and how one plays in a meter: the
    // tick in crotchets, and whether a division divides the bar (Auto and a bar always do).
    struct MetronomeRhythm { const char* name; float value; };
    static std::array<MetronomeRhythm, 10> metronomeRhythms();
    static bool metronomeRhythmFits (float rhythm, TimeSignature);
    static double metronomeTickBeats (float rhythm, TimeSignature);
    struct MetronomeSettings
    {
        bool enabled = false, accent = true, recordingOnly = false;
        float gain = .6f;
        // 0, 1, 2 or 4 bars of the project meter, as the reference offers. This is the application's
        // count-in (Preferences::countInBars): setting it is not an undo step or kept with a project.
        int countInBars = 0;
        // Rhythm, as the reference's: 0 Auto (the meter's denominator), -1 one tick a bar, or a
        // division in crotchets from metronomeRhythms. A division that does not divide the bar
        // plays as Auto. Kept with the project.
        float rhythm = 0;
        bool operator== (const MetronomeSettings&) const = default;
    };
    // A controller mapping's map mode, as the reference's (static reading of its code), in its order: Absolute; the
    // relative Signed Bit, BinOffset, 2's Comp. and Signed Bit 2, whose steps grow through fixed tables as an encoder
    // turns faster; Absolute (14bit), the controller with the one 32 above it as its fine half; and the four relative
    // modes taken linearly. Learning detects it (see setMidiLearnTarget). A note's mapping is Absolute.
    enum class MapMode { absolute, signedBit, binaryOffset, twosComplement, signedBit2, absolute14, linearSignedBit, linearBinaryOffset, linearTwosComplement, linearSignedBit2 };
    static constexpr int mapModeCount = 10;
    // Its name, as the reference's chooser lists it.
    static juce::String mapModeName (MapMode);
    // A MIDI mapping (see setMidiLearnTarget): a controller, or a note, on a channel and the target
    // it drives between minimum and maximum, in the target's own units.
    struct MidiMapping
    {
        juce::String target;
        int channel = 1, controller = 0; // A note mapping's controller is its note number.
        float minimum = 0, maximum = 1;
        bool note = false;
        MapMode mode = MapMode::absolute;
        bool operator== (const MidiMapping&) const = default;
    };
    // A computer key and the target it drives in Key Map Mode (see setKeyLearnTarget).
    struct KeyMapping
    {
        juce::String target;
        juce::juce_wchar key = 0;
        float minimum = 0, maximum = 1;
        bool operator== (const KeyMapping&) const = default;
    };
    // The Session mixer's sections, as the reference's View menu shows and hides them; its default
    // Set shows In/Out, Sends, the Returns and the Mixer and hides Track Delay and the Crossfader. Kept with the
    // project as view state, not as undo steps.
    struct MixerSections
    {
        bool inOut = true, sends = true, returns = true, mixer = true, trackDelay = false, crossfader = false;
        bool shown = true; // The whole mixer in its view, as the reference's View > Mixer.
        // How much taller than at first its faders and meters are, in pixels (0 to maximumExtraVolume),
        // as dragging the reference's mixer's top edge makes its volume section taller.
        int extraVolumeHeight = 0;
        static constexpr int maximumExtraVolume = 600;
        bool operator== (const MixerSections&) const = default;
    };
    struct ArrangementViewport
    {
        double firstBeat = 0, visibleBeats = 205.75;
        bool operator== (const ArrangementViewport&) const = default;
    };
    // View > Arrangement Track Controls, as the reference's: the Arrangement headers' routing (In/Out),
    // volume and pan (Volume) and Track Delay (Track Options), and the return tracks in the
    // Arrangement. Its default Set's ArrangerIO, ArrangerVolume, ArrangerTrackOptions and ArrangerReturns.
    struct ArrangementControls
    {
        bool inOut = true, volume = true, trackOptions = false, returns = true;
        bool operator== (const ArrangementControls&) const = default;
    };
    // How the Arrangement's time ruler counts, as the reference's Options > Time Ruler Format offers:
    // minutes and seconds, or SMPTE frames at 24, 25 or 30 a second, 30 drop-frame (at 29.97) or
    // 29.97 without dropping.
    enum class TimeFormat { minutesSeconds, smpte24, smpte25, smpte30, smpte30Drop, smpte2997 };
    struct Snapshot
    {
        juce::String name;
        juce::File projectFile;
        uint64_t projectGeneration = 0; // Transient identity; changes only on successful New/Load.
        bool dirty = false, playing = false, recording = false, looping = false;
        bool sessionRecording = false; // Session takes are recording or a clip is overdubbing.
        bool recordWaiting = false; // Record was pressed with Start Playback with Record off, and waits for Play.
        double position = 0, duration = 0, tempo = 120, loopStart = 0, loopEnd = 8, cpu = 0;
        double insertMarker = 0; // Seconds: where Play starts.
        TimeSignature timeSignature; // The meter at the playhead.
        // The time signature markers in beat order, the first at beat 0.
        std::vector<TimeSignatureChange> timeSignatures { TimeSignatureChange {} };
        // The tempo map; one point at beat 0 for a constant tempo. `tempo` is the tempo at the playhead.
        std::vector<TempoPoint> tempoMap { TempoPoint {} };
        int nudging = 0; // Nudge Down (-1) or Up (+1) in effect on playback's tempo; the song tempo above stays.
        bool nudgeDownHeld = false, nudgeUpHeld = false; // The Nudge buttons, as the reference's transport keeps them.
        float masterPeakL = 0, masterPeakR = 0, masterGainDb = 0, masterPan = 0;
        bool masterPanAutomated = false;
        std::vector<PluginInfo> mainPlugins; // The Main's audio devices, in chain order.
        float crossfader = 0; // -1 is fully A, +1 fully B.
        CrossfadeCurve crossfadeCurve = CrossfadeCurve::constantPower;
        AutomationLane masterVolumeAutomation;
        std::vector<TrackInfo> tracks;
        // Automatic colours (see the track colours contract): the project's colour sequence index, as the
        // reference's ColorSequenceIndex (-1 before one is drawn); the sequence slots the picker for audio,
        // MIDI and group tracks and the one for returns and the Main give next (-1 before they start); and
        // the Main's colour, transparent for none.
        int colourSequence = -1, nextTrackColour = -1, nextReturnColour = -1;
        juce::Colour mainColour;
        std::vector<GroupInfo> groups;
        std::vector<SceneInfo> scenes;
        // Enable Follow Actions Globally, on at first, not saved or undone; followActionsInUse says whether a clip, or a
        // scene with clips, has an active Follow Action (followactions::active), as the reference greys the switch without.
        bool followActionsEnabled = true, followActionsInUse = false;
        std::vector<LocatorInfo> locators;
        std::vector<GrooveInfo> grooves; // The groove pool, in pool order.
        bool automationArm = true, punchIn = false, punchOut = false;
        juce::File previewing; // The file the browser preview is playing, if any.
        std::vector<MidiMapping> midiMappings; // Those whose targets exist.
        juce::String midiLearnTarget;
        std::vector<KeyMapping> keyMappings; // Those whose targets exist.
        juce::String keyLearnTarget;
        float previewVolumeDb = -6; // The cue volume, which previews play at.
        // The cue: Cue Out (empty for the Master Out's), the cue volume, whether Cue mode is chosen,
        // whether Cue Out is apart from the Master Out so that it can apply, and whether it does.
        juce::String cueOutput;
        float cueVolumeDb = -6;
        bool cueModeChosen = false, cueAvailable = false, cueMode = false;
        bool soloInPlace = true;
        bool loopIsSongStart = false; // The loop brace's Set Song Start Time Here.
        MixerSections mixerSections;
        MixerSections arrangementMixerSections { .shown = false };
        ArrangementControls arrangementControls;
        bool arrangementOverview = true;
        TimeFormat timeRulerFormat = TimeFormat::minutesSeconds;
        bool sceneSettingsShown = false;
        bool automationOverridden = false; // Some lane with points is switched off.
        // The last clip or scene a mapped control launched: its track (-1 for a scene) and scene, with
        // a serial that changes with each launch, for Select on Launch.
        struct RemoteLaunch { int serial = 0, track = -1, scene = -1; bool operator== (const RemoteLaunch&) const = default; };
        RemoteLaunch remoteLaunch;
        // A mapped control Pick-Up is waiting for, as the reference's status bar shows it (static reading of its code):
        // its value and the controller's, in its own units, until a move picks it up.
        struct PickUp { juce::String target; float expected = 0, received = 0; bool operator== (const PickUp&) const = default; };
        std::optional<PickUp> pickUp;
        float grooveAmount = 100; // Global Amount, 0-130%: scales every groove's Timing, Random and Velocity.
        LaunchQuantisation launchQuantisation = LaunchQuantisation::bar;
        MetronomeSettings metronome;
        RecordQuantisation recordQuantisation = RecordQuantisation::none;
        double countInBeatsRemaining = 0;
    };

    // A Session without audio devices uses no physical MIDI ports either, unless midiPortPrefix
    // names some: then only ports whose names start with it are used, as a test's own ports are.
    explicit Session (bool enableAudioDevices = true, std::unique_ptr<juce::AudioIODeviceType> customDeviceType = {}, juce::String midiPortPrefix = {});
    ~Session() override;
    Snapshot snapshot() const;
    // MIDI reaching the track mixer. On a device-free track this is its chain input. A read
    // consumes short attacks since the previous read; a newly selected track can discard them.
    int readTrackMixerMidiVelocity (const juce::String& trackId, bool includeAttacks = true) const;
    juce::Result newProject();
    // Halftrack's own colour palette, laid out as the reference's: 5 rows of 14, a hue to a column and the
    // last column grey, lighter rows first. Automatic colours are its indices.
    static constexpr int paletteColumns = 14, paletteRows = 5, paletteSize = paletteColumns * paletteRows;
    static juce::Colour paletteColour (int index);
    // The automatic colours a colour sequence index chooses, as palette indices in order: one of the
    // reference's eight sequences of 17, or with Reduced Automatic Colors its one of 11 (static reading).
    static std::vector<int> automaticColours (int sequenceIndex, bool reduced);
    // Seeds the generator automatic colours are drawn from, the reference's minstd, which it seeds once
    // per run from the system; for tests.
    static void seedColourGenerator (std::uint32_t seed);
    // A new project like the reference's built-in default Set (read from its bundle, 2026-10-22):
    // two MIDI tracks without instruments, two audio tracks, and returns with a reverb and a delay,
    // so 1-MIDI, 2-MIDI, 3-Audio, 4-Audio, A- and B- named by their devices, with eight scenes at
    // 120 BPM in 4/4. The interface starts and makes new projects from it unless a default set has
    // been saved; newProject keeps the plainer project of two audio tracks the suites build on.
    juce::Result newBuiltInDefaultProject();
    struct ProjectView
    {
        bool session = false, detailVisible = true, clipDetail = false, stackedDevices = false;
        juce::String trackId, sceneId, clipId;
    };
    std::optional<ProjectView> projectView() const;
    void setProjectView (const ProjectView&);

    juce::Result loadProject (const juce::File&);
    juce::Result saveProject (const juce::File&);
    // Save a Copy, as the reference's File menu has it: writes the project to another file with its
    // media collected beside it, keeping the open project's file, media and unsaved changes.
    juce::Result saveProjectCopy (const juce::File&);
    // Saving over a project file first keeps the version it replaces, as the reference keeps a Set's
    // backups: "<name> [YYYY-MM-DD HHMMSS].halftrack", stamped with when that version was saved, in the
    // Backup folder of its Assets, with its media paths relative to there. The ten newest are kept.
    // projectBackups lists the open project's, the newest first.
    juce::Array<juce::File> projectBackups() const;
    // Audio files and samples the project refers to that are not on disk. Opening and saving keep
    // their references, and clips whose file is missing play silence.
    juce::Array<juce::File> missingMedia() const;
    // The folder the project's media is collected into: "<name> Assets" beside the project file, or a
    // temporary one while the project is unsaved. It may not exist yet.
    juce::File projectAssets() const;
    // Searches `folder` and its subfolders for missing files by name and relinks each readable
    // match; `found` is how many files were relinked. Not undoable; the project then needs saving.
    juce::Result locateMissingMedia (const juce::File& folder, int& found); // Copies media into <name> Assets beside the .halftrack file.
    // Crash recovery. writeRecovery atomically writes the open project, media by absolute path, without
    // collecting media or changing the project's file, history or unsaved state. recoverProject opens one
    // as an untitled project with unsaved changes and reports the project it was recovered from.
    juce::Result writeRecovery (const juce::File&);
    // A default set is a project template: saveDefaultSet writes the open project like a recovery copy,
    // and newProjectFromDefaultSet opens one as a new, untitled, unchanged project.
    juce::Result saveDefaultSet (const juce::File&);
    juce::Result newProjectFromDefaultSet (const juce::File&);
    juce::Result recoverProject (const juce::File& recovery, juce::File& recoveredFrom);
    // New tracks, as the reference's Insert commands make them (static reading of its code). An audio
    // or MIDI track goes right after the track `after` names, inside its group, or after a group
    // `after` names and everything in it; with `after` empty or naming a return it goes after the
    // other tracks, before the returns. A return track goes right after the return `after` names,
    // otherwise after the other returns. An empty name is automatic (see renameTrack). One undo step.
    // Save as Default Audio/MIDI Track, as the reference's: writes the track's devices and mixer at
    // their current values, without clips, automation, take lanes or sends, to a file. Frozen tracks
    // are refused. With the files named by setDefaultTrackFiles, new audio and MIDI tracks start from
    // them (not those of a new project, nor Slice to New MIDI Track's), with a new colour.
    juce::Result saveTrackAsDefault (const juce::String& trackId, const juce::File& file);
    void setDefaultTrackFiles (const juce::File& audio, const juce::File& midi);
    // Live Clips, as the reference's (its manual, Managing Files and Sets): a clip in a .halftrackclip file with its clip
    // and envelope settings and its track's devices, an audio clip's sample copied beside the file into Samples.
    // Loading puts it in the Arrangement at a beat or into a Session slot, its sample collected into the project. With
    // trackIndex -1 a new track is made from the saved one; onto a track with neither clips nor devices (the built-in
    // synth counting as none) its devices come too; onto any other track the clip alone comes, its envelopes keeping
    // only the mixer's. One undo step.
    static constexpr const char* liveClipExtension = ".halftrackclip";
    struct LiveClip { juce::String name; bool midi = false; double lengthBeats = 0; int devices = 0; };
    juce::Result saveLiveClip (const juce::String& clipId, const juce::File&);
    juce::Result readLiveClip (const juce::File&, LiveClip&) const;
    static juce::Result inspectLiveClip (const juce::File&, LiveClip&);
    juce::Result loadLiveClip (const juce::File&, int trackIndex, double startBeat, juce::String& clipId);
    juce::Result loadLiveClipToSlot (const juce::File&, int trackIndex, int sceneIndex, juce::String& clipId);
    // Another project's tracks, as the reference's browser unfolds a Set: listed from its file without opening it
    // (groups followed by what is in them, one level deeper), and imported whole, with their clips, devices and
    // automation, before the track or group `before` names (or after the other tracks), a group with everything in it.
    // With no tracks named, its top-level tracks and groups come. Returns are not imported, and sends to returns are
    // left out. The project is read with every check opening it makes; one undo step.
    struct ProjectTrack { juce::String id, name; bool midi = false, group = false, returnTrack = false; int depth = 0; };
    static juce::Result listProjectTracks (const juce::File&, std::vector<ProjectTrack>&);
    juce::Result importProjectTracks (const juce::File&, const juce::StringArray& trackIds, const juce::String& before, juce::StringArray& created);
    juce::Result addAudioTrack (juce::String name = {}, const juce::String& after = {});
    juce::Result addMidiTrack (juce::String name = {}, const juce::String& after = {});
    juce::Result addReturnTrack (juce::String name = {}, const juce::String& after = {});
    // A project has at most 12 return tracks, as the reference's Insert Return Track allows.
    static constexpr int maximumReturnTracks = 12;
    juce::Result setTrackSendGain (int sourceTrackIndex, const juce::String& returnTrackId, float decibels);
    // A group's send, as a track's: the reference's group mixers have one per return.
    juce::Result setGroupSendGain (const juce::String& groupId, const juce::String& returnTrackId, float decibels);
    // A send's automation, as the reference's Send lanes: beat points in decibels from -100 (Off) to
    // 0, the send's knob moving straight along the send law between them, curved as track automation
    // is. Empty points restore the send's manual level; points on a send that is Off make it, Off.
    // One undo step; refused while recording, except automation recording, or exporting.
    juce::Result setSendAutomation (const juce::String& trackId, const juce::String& returnTrackId, const AutomationLane&);
    juce::Result setReturnSendMode (const juce::String& returnTrackId, SendMode);
    // Imports a MIDI file's tracks from a beat; with `timeSignatures` its time signatures become
    // markers from there, as the reference offers when importing. One undo step.
    juce::Result importMidiFile (const juce::File&, double startBeat, std::vector<juce::String>& clipIds, bool timeSignatures = false);
    // A MIDI file dropped onto a MIDI track, as the reference takes MIDI files dragged onto tracks and take lanes (its
    // manual, section 21.4): every track of the file in one clip named for it, from a beat, on the track's main lane,
    // or in the take lane `laneId` names. One undo step; `clipId` names the new clip.
    juce::Result importMidiFileToTrack (const juce::String& trackId, const juce::String& laneId, const juce::File&, double startBeat, juce::String& clipId);
    // A MIDI file's valid time signatures, in its beats.
    static std::vector<TimeSignatureChange> midiFileTimeSignatures (const juce::File&);
    juce::Result exportMidiClip (const juce::String& clipId, const juce::File&);
    // Browser preview: a separate preview Edit plays an audio file on the audio device, beside the
    // project and outside it, at the preview volume. Another file replaces it; it stops at its end.
    juce::Result previewFile (const juce::File&);
    void stopPreview();
    juce::Result setPreviewVolume (float decibels); // The cue volume, -70 (off) to +6 dB.
    // Cueing, after the reference's Cue Out, Cue Volume and Solo/Cue switch (static reading of its
    // code). The click and previews always play on Cue Out at the cue volume, as do cued tracks.
    // Cue mode turns the tracks' solo switches into cue switches: a cued track's Post FX signal,
    // before its fader, pan and activator, is heard on Cue Out at unity, and it plays on to its own
    // output as before. The switches keep their state between the modes, and groups cannot be
    // cued. Cue mode needs a Cue Out sharing no channel with the Master Out; otherwise Solo
    // applies, and the choice is kept for when it can. Cue Out and the mode are kept with the
    // project, not as undo steps; the cue volume (-6 dB at first) is kept and is one.
    juce::String cueOutput() const;
    juce::Result setCueOutput (const juce::String& outputName); // Empty for the Master Out's.
    float cueVolumeDb() const;
    juce::Result setCueVolume (float decibels); // -70 (off) to +6 dB.
    juce::Result setCueMode (bool cue);
    // Solo in Place, after the reference's (on at first, kept with the project, not an undo step):
    // soloing tracks keeps the returns audible, fed by the soloed tracks' sends, unless a return is
    // soloed. Off, soloed tracks are heard without the returns.
    bool soloInPlace() const;
    juce::Result setSoloInPlace (bool);
    // The loop brace's Set Song Start Time Here, as the reference's (static reading of its code):
    // while it is on, Play and Record from a stop start at the loop's start, the loop on or off,
    // leaving the insert marker where it is. Kept with the project; one undo step.
    bool loopIsSongStart() const;
    juce::Result setLoopIsSongStart (bool);
    // A locator's Set Song Start Time Here, as the reference's: the locator becomes the song's start,
    // so Play from a stop starts there, taking it from the loop brace or another locator, since
    // one thing holds it at a time; one undo step. Moving the locator moves the song's start and
    // deleting it clears it. The loop brace's setLoopIsSongStart takes it from a locator likewise.
    juce::Result setLocatorSongStart (const juce::String& locatorId, bool);
    // The Session mixer's sections, as the reference's View menu shows and hides them (see MixerSections).
    MixerSections mixerSections() const;
    void setMixerSections (const MixerSections&);
    // The Arrangement's mixer, as the reference's View > Mixer shows it at the bottom of the
    // Arrangement: hidden at first (its Set's MixerInArrangement), with sections of its own (its
    // ArrangerMixer states: In/Out, Sends and Volume shown, Track Delay and the crossfader hidden).
    // Its returns show as the Arrangement's do (ArrangementControls::returns), so `returns` is not
    // kept. Kept with the project as view state, as mixerSections is.
    MixerSections arrangementMixerSections() const;
    void setArrangementMixerSections (const MixerSections&);
    // The Arrangement's overview, as the reference's View > Overview shows it; its default Set shows
    // it. Kept with the project as view state, not as an undo step.
    bool arrangementOverview() const;
    void setArrangementOverview (bool);
    ArrangementViewport arrangementViewport() const;
    void setArrangementViewport (ArrangementViewport);
    // Kept with the project as view state, outside the undo history, as mixerSections is.
    ArrangementControls arrangementControls() const;
    void setArrangementControls (const ArrangementControls&);
    // Options > Arrangement Overdub, as the reference's: a MIDI take recorded in the Arrangement adds its
    // notes to the clips it records over instead of replacing them. Kept with the project; off at first.
    bool arrangementOverdub() const;
    void setArrangementOverdub (bool);
    // Options > Lock Envelopes: Preferences::lockEnvelopes, set outside the undo history.
    bool lockEnvelopes() const;
    void setLockEnvelopes (bool);
    // Options > Snap Automation to Grid, as the reference's: automation breakpoints placed or moved near
    // a grid line snap to it. Kept with the project, outside the undo history; on at first, as in the
    // reference's default Set.
    bool snapAutomationToGrid() const;
    void setSnapAutomationToGrid (bool);
    // Options > Delay Compensation, as the reference's: on, the engine holds every path back to line
    // up with the most delayed one; off, each device's delay is heard and Track Delay does nothing.
    // Kept with the project, outside the undo history; on at first, as in the reference's default Set.
    // Renders keep compensating.
    bool delayCompensation() const;
    void setDelayCompensation (bool);
    // Kept with the project as view state, as the reference's Set keeps its SmpteFormat (minutes and
    // seconds in its default Set).
    TimeFormat timeRulerFormat() const;
    void setTimeRulerFormat (TimeFormat);
    // Whether the scenes show their tempo and time signature fields, as the reference's View and scene
    // menus switch them; its default Set hides them. Kept with the project as view state.
    bool sceneSettingsShown() const;
    void setSceneSettingsShown (bool);
    juce::Result addMidiClip (const juce::String& trackId, double startBeat, double lengthBeats);
    // Take lanes. Arrangement recording puts each pass on an armed track in a take lane (reusing a lane
    // with nothing at or after the pass's start) as well as the main lane. Comping copies a lane's
    // material in a time range into the main lane, replacing what was there, as one undo step;
    // cycling replaces it with the next or previous lane holding material in the range.
    juce::Result insertTakeLane (const juce::String& trackId, juce::String& laneId);
    juce::Result removeTakeLane (const juce::String& laneId);
    // Duplicate Take Lane: a copy of a lane and its takes, with fresh identities, just below it and keeping
    // its name, the linked tracks' lanes at its place copied with it. One undo step.
    juce::Result duplicateTakeLane (const juce::String& laneId, juce::String& copyId);
    // Deletes take lanes, with the lanes at their places on linked tracks, as one undo step, as the
    // reference's Delete All Take Lanes does for the selected tracks.
    juce::Result removeTakeLanes (const juce::StringArray& laneIds);
    // The tracks' take lanes from which nothing in their main lanes came, by comping or as the pass
    // recorded into both, for Delete Unused Take Lanes; as the reference counts a lane used when one of
    // its takes is in the main lane (0x103827a2c).
    juce::StringArray unusedTakeLanes (const juce::StringArray& trackIds) const;
    juce::Result renameTakeLane (const juce::String& laneId, const juce::String& name);
    // Moves a take lane to another place among its track's lanes, with the lanes at its place on linked tracks, as
    // the reference reorders lanes by dragging or with Cmd and the arrow keys. One undo step.
    juce::Result moveTakeLane (const juce::String& laneId, int newIndex);
    // A take lane's height in pixels (minimumTrackHeight to maximumTrackHeight; 0 for the usual one), kept with the
    // project as a track's is, outside the undo history.
    juce::Result setTakeLaneHeight (const juce::String& laneId, int pixels);
    // Puts an audio file into a take lane at a time, as the reference takes samples dragged onto take lanes (its
    // manual, section 21.4): copied into the project's media, as an import is, the main lane unchanged. One undo step.
    juce::Result importAudioToTakeLane (const juce::String& laneId, const juce::File&, double startSeconds);
    juce::Result compTake (const juce::String& laneId, double startSeconds, double endSeconds);
    juce::Result cycleTake (const juce::String& trackId, double startSeconds, double endSeconds, bool next);
    // Auditions a take lane: it plays in place of its track's main lane, which the snapshot keeps
    // showing, until another lane is auditioned, auditioning stops, or anything is edited, undone,
    // redone, recorded, saved or exported. The swap keeps no undo history.
    juce::Result auditionTakeLane (const juce::String& laneId);
    void stopAuditioning();
    // Capture MIDI, after the reference's: the notes played into armed or In-monitored MIDI tracks are kept from the
    // last time the transport started or stopped. Capturing takes the tracks played last (whose latest note started
    // within 5 ms of the latest), each one's notes after its last silence of over 20 seconds. Played while the
    // transport ran, they keep their beats in a bar-aligned clip. Played with it stopped, the reference's analysis
    // places them (see CaptureTempo.h): the tempo they were played at becomes the project's (found freely when no other
    // track has clips and the tempo is 120, or what it was before the last capture set it; weighed against the
    // project's otherwise), and the clip loops their last phrase, one to eight bars, from the start marker. In the
    // Arrangement the clip starts at the insert marker. In the Session it goes into the highlighted scene when every
    // captured track has an empty slot there, else into the scene after those tracks' lowest clip (added if needed,
    // and given in capturedScene), and plays. One undo step; a tempo weighed against other clips changes in a second.
    enum class CaptureDestination { arrangement, session };
    juce::Result captureMidi (CaptureDestination, juce::StringArray& createdClipIds, int highlightedScene = 0, int* capturedScene = nullptr);
    bool hasCapturedMidi() const;
    juce::Result addScene (juce::String name = {});
    juce::Result removeScene (int sceneIndex);
    juce::Result duplicateScene (const juce::String& sceneId, juce::String& duplicatedSceneId);
    // Capture and Insert Scene, after the reference: a new scene after the given one (or at the end)
    // holding the clips now playing, one per track, which play on in it without interruption; copies
    // of them stay in their old scenes. Refused when none plays. One undo step.
    juce::Result captureAndInsertScene (int afterSceneIndex, juce::String& sceneId);
    // Consolidate Time to New Scene, after the reference: each track's material in an Arrangement
    // time selection becomes one looping clip, as Consolidate makes it, in a new scene after the
    // given one (or at the end). The Arrangement is left as it was. One undo step.
    juce::Result consolidateTimeToNewScene (const juce::StringArray& trackIds, double startSeconds, double endSeconds, int afterSceneIndex, juce::String& sceneId);
    juce::Result moveScene (const juce::String& sceneId, int destinationIndex);
    juce::Result renameScene (int sceneIndex, const juce::String& name);
    // The scene colour grid and Reset Color, after the reference's scene menu: each listed scene takes
    // the colour, or loses its own with none. One undo step.
    juce::Result setSceneColours (const juce::StringArray& sceneIds, std::optional<juce::Colour>);
    // Each is one undo step; an empty value clears it. Tempos run 20 to 999 BPM, meters 1 to 99 over 1, 2, 4, 8 or 16.
    juce::Result setSceneTempo (const juce::String& sceneId, std::optional<double> bpm);
    juce::Result setSceneTimeSignature (const juce::String& sceneId, std::optional<TimeSignature>);
    juce::Result importAudioToSlot (const juce::File&, int trackIndex, int sceneIndex);
    struct SlotRef { int track = -1, scene = -1; auto operator<=> (const SlotRef&) const = default; };
    // A batch fills consecutive empty MIDI slots and may append scenes. Track -1 creates a MIDI track.
    // Each file's parts are merged into one editable clip. The complete import is a single undo step.
    juce::Result importMidiFilesToSlots (const juce::Array<juce::File>&, int trackIndex, int firstScene, SlotRef& placed);
    // A single file fills an existing slot and returns its clip's stable ID.
    juce::Result importMidiFileToSlot (const juce::File&, int trackIndex, int sceneIndex, juce::String& clipId);
    juce::Result addMidiClipToSlot (const juce::String& trackId, int sceneIndex, double lengthBeats = 4);
    juce::Result clearSlot (int trackIndex, int sceneIndex);
    // Moving and copying Session clips, after the reference's grid. A clip goes to a slot of a track
    // of its kind (MIDI or audio), replacing any clip there. Moved within its track a clip keeps
    // playing; moved to another track it stops. A copy has new identities. Each is one undo step.
    juce::Result moveSlotClip (int fromTrack, int fromScene, int toTrack, int toScene, bool copy = false);
    // Duplicate: a copy in the slot below, or in a new scene inserted below when that slot is taken
    // or the clip is in the last scene. `duplicateScene` is where it went.
    juce::Result duplicateSlotClip (int trackIndex, int sceneIndex, int& duplicateScene);
    // The Session clipboard: a slot's clip, its audio kept in a copy of its own, so it pastes into
    // this or another project. There is one clipboard, as in the reference: a slot clip's copy also
    // pastes into the Arrangement (pasteMidiClip, pasteAudioClip), and an Arrangement clip's into a
    // slot, a MIDI clip keeping its beats. A time selection's copy clears it.
    juce::Result copySlotClip (int trackIndex, int sceneIndex, bool cut = false);
    bool hasSlotClipboard() const;
    // Pastes the copied clip into a slot; a copy of several slots pastes with its top-left clip there
    // and the rest at their places from it, all or none.
    juce::Result pasteSlotClip (int trackIndex, int sceneIndex);
    // A clip dragged between the views, as the reference's manual describes (dragging it over the
    // other view's selector): a slot clip copied into the Arrangement at a time on a track of its
    // kind, or an Arrangement clip copied into a slot, replacing what is there, each as the
    // clipboard's copy and paste do but leaving the clipboard as it was. One undo step.
    juce::Result copySlotClipToArrangement (int trackIndex, int sceneIndex, const juce::String& trackId, double startSeconds, juce::String& copyId);
    juce::Result copyClipToSlot (const juce::String& clipId, int trackIndex, int sceneIndex);
    // Several slots at once, as the reference's grid selection, each one undo step: their clips moved
    // or copied by a number of tracks and scenes (refused if any would leave the grid or land on a
    // track of the wrong kind; clips there are replaced), cleared, or copied (or cut) keeping their
    // places from the top-left one.
    juce::Result moveSlotClips (const std::vector<SlotRef>&, int trackDelta, int sceneDelta, bool copy = false);
    // Drops selected clips into the open space after the normal tracks, preserving offsets from the anchor scene.
    juce::Result dropSlotsOnNewTracks (const std::vector<SlotRef>&, SlotRef anchor, int targetScene, bool copy, juce::String& newAnchorTrackId);
    juce::Result clearSlots (const std::vector<SlotRef>&);
    // Crop for Session clips, after the reference's slot command (enabled 0x103a40a4c): each clip keeps only
    // the content it plays, its loop or its span from its start, which then begins the clip. A MIDI clip
    // loses its notes outside it, cut at its edges; a warped audio clip without warp markers gets a new
    // sample in the project's Assets holding only that audio. One undo step.
    juce::Result cropSessionClips (const juce::StringArray& clipIds);
    bool canCropSessionClips (const juce::StringArray& clipIds) const;
    // Add or Remove Stop Button, after the reference's slot command: an empty slot without a stop button
    // launches nothing, so launching it or its scene leaves its track playing. One undo step.
    juce::Result setSlotStopButtons (const std::vector<SlotRef>&, bool stopButton);
    juce::Result copySlotClips (const std::vector<SlotRef>&, bool cut = false);
    // Create Follow Action Chain, as the reference's (static reading; see the follow actions contract): each track's clips in
    // the slots play round in scene order. Every one's Follow Action is reset to the defaults and switched on, its action A
    // Next to a clip in the next row, else Jump to the next clip's row; the last jumps back to the first, and a track's lone
    // clip gets Play Again. Empty slots are passed over. One undo step.
    juce::Result createFollowActionChain (const std::vector<SlotRef>&);
    juce::Result launchSlot (int trackIndex, int sceneIndex);
    // A launch button press/release applying the slot clip's launch mode. velocity is a pressing
    // note's velocity over 127, which the clip's Velocity amount applies; any other press is 1.
    juce::Result pressSlot (int trackIndex, int sceneIndex, float velocity = 1.0f);
    juce::Result releaseSlot (int trackIndex, int sceneIndex);
    // Records the armed track's input into an empty slot from the next launch boundary. Pressing the
    // recording slot again ends the take on the grid and plays it in loop; stopping the track keeps it silent.
    juce::Result recordSlot (int trackIndex, int sceneIndex);
    // Session Record: armed tracks record new clips into the scene's empty slots, and an armed MIDI
    // track whose slot holds a MIDI clip launches it and overdubs, adding the notes played at their
    // looped positions as one undo step. Pressed again, new takes end on the launch grid and loop,
    // and overdubbing stops.
    juce::Result sessionRecord (int sceneIndex);
    juce::Result setClipLaunchSettings (const juce::String& clipId, const LaunchSettings&);
    juce::Result launchScene (int sceneIndex);
    juce::Result stopLauncherTrack (int trackIndex);
    juce::Result stopAllLauncherClips();
    juce::Result returnToArrangement();
    juce::Result setLaunchQuantisation (LaunchQuantisation);
    // The grids in the reference's menu order, with its names.
    static std::vector<std::pair<juce::String, LaunchQuantisation>> launchQuantisations();
    static std::vector<std::pair<juce::String, ClipQuantisation>> clipQuantisations();
    juce::Result addMidiNote (const juce::String& clipId, int pitch, double startBeat, double lengthBeats, float velocity);
    // Input IDs are ignored. Successful insertion replaces insertedIds in input order; failure leaves it unchanged.
    // The added notes win over notes of the same pitch they overlap, as the reference's do (see setSelectedNotes),
    // unless winOverlaps is false (a copy drag's copies, left where the dragged notes were).
    juce::Result addMidiNotes (const juce::String& clipId, const std::vector<MidiNoteInfo>& notes, juce::StringArray& insertedIds, bool winOverlaps = true);
    // The editor's selection of a MIDI clip's notes. As in the reference (static reading; see the note overlaps
    // contract), notes added or edited win over the notes of the same pitch they overlap: a note starting before one
    // and sounding past its start ends there, and one starting at or inside it goes. While the same notes stay selected
    // and are edited again, what they cut short or took away comes back first, and deleting them brings it back; a
    // change of this selection, any other edit, and undo keep what was resolved.
    void setSelectedNotes (const juce::String& clipId, const juce::StringArray& noteIds);
    juce::Result updateMidiNote (const juce::String& clipId, const juce::String& noteId,
                                 int pitch, double startBeat, double lengthBeats, float velocity);
    juce::Result updateMidiNotes (const juce::String& clipId, const std::vector<MidiNoteInfo>& notes);
    juce::Result setMidiNotesActive (const juce::String& clipId, const juce::StringArray& noteIds, bool active);
    // Each is one undo step for the notes given. A clip with notes that vary plays them differently
    // on each pass of its loop, through 64 passes that repeat.
    juce::Result setMidiNotesChance (const juce::String& clipId, const juce::StringArray& noteIds, float chance);
    // Sets one of a note's expression curves as one undo step; no points removes it.
    juce::Result setMidiNoteExpression (const juce::String& clipId, const juce::String& noteId, NoteExpression, const std::vector<ExpressionPoint>&);
    juce::Result setMidiNotesVelocityRange (const juce::String& clipId, const juce::StringArray& noteIds, int range);
    // The notes' release velocity, their note-offs' velocity from 0 to 127, as one undo step.
    juce::Result setMidiNotesReleaseVelocity (const juce::String& clipId, const juce::StringArray& noteIds, int velocity);
    juce::Result splitMidiNotes (const juce::String& clipId, const juce::StringArray& noteIds, double splitBeat, juce::StringArray& insertedIds);
    // Probability groups, as the reference's (its manual, section 10.5.13.1): grouped notes share one
    // chance, the earliest's when grouped. On each pass a Play All group plays all its notes or none,
    // and a Play One group, at its chance, one of them chosen at random. Grouping takes the notes out of
    // other groups; a group left with one note ends. Changing a grouped note's chance changes the
    // group's. Each is one undo step.
    juce::Result groupMidiNotes (const juce::String& clipId, const juce::StringArray& noteIds, bool playOne);
    juce::Result ungroupMidiNotes (const juce::String& clipId, const juce::StringArray& noteIds);
    juce::Result transformMidiNotes (const juce::String& clipId, const juce::StringArray& noteIds, NoteTransform, double gridBeats);
    // Applies a note tool in one undo step. A transformation replaces the chosen notes with its
    // result; a generator replaces any chosen notes with its own, Euclidean and Seed filling the clip.
    // Quantize and Time Warp move the chosen notes themselves, keeping their identities and properties.
    // Current Grid (Grid for Rhythm and Shape) is `gridBeats`, the editor's grid.
    // Rhythm, Shape, Stacks and Time Warp work in a time range, as the reference's tools do: `timeRange`, the
    // editor's time selection in content beats, or else the clip's loop brace whether or not the loop is on, inside
    // the clip. They play the clip's scale while its Scale Mode is on, and on a Drum Rack the keys it has pads for.
    // Rhythm also clears the notes of its key that start in the range.
    juce::Result applyNoteTool (const juce::String& clipId, const juce::StringArray& noteIds, const NoteToolSettings&, juce::StringArray& resultIds,
                                double gridBeats = 0.25, std::optional<std::pair<double, double>> timeRange = std::nullopt);
    // The context those tools have in a MIDI clip for `timeRange` (or its loop brace); nothing for an unknown clip
    // or a range with nothing of the clip in it.
    std::optional<NoteToolContext> noteToolContext (const juce::String& clipId, std::optional<std::pair<double, double>> timeRange = std::nullopt) const;
    juce::Result removeMidiNote (const juce::String& clipId, const juce::String& noteId);
    // Replaces one controller lane of a MIDI clip in one undo step; no points removes the lane.
    juce::Result setMidiControllerLane (const juce::String& clipId, int controller, const std::vector<ControllerPoint>& points);
    // The project's current scale, as the reference's Set has one: the foreground clip's (the clip view sets it), which new
    // MIDI clips take, drawn or recorded, as the reference's manual describes. Kept with the project, outside the undo
    // history.
    ScaleSettings currentScale() const;
    void setCurrentScale (const ScaleSettings&);
    juce::Result setClipScale (const juce::String& clipId, const ScaleSettings&);
    // Groove pool edits, one undo step each. addGroove copies a groove (from grooveLibrary or a file) into
    // the pool; extractGroove makes one from a MIDI clip's notes; setGroove replaces a pool groove's name,
    // Base, amounts and pattern; removeGroove sets the clips that used it to None.
    juce::Result addGroove (const GrooveInfo&, juce::String& grooveId);
    juce::Result extractGroove (const juce::String& clipId, juce::String& grooveId);
    juce::Result setGroove (const juce::String& grooveId, const GrooveInfo&);
    juce::Result removeGroove (const juce::String& grooveId);
    juce::Result setGrooveAmount (float percent);
    // A MIDI clip's groove; an empty id is None. Commit writes the groove into the clip's notes and sets it to None.
    juce::Result setClipGroove (const juce::String& clipId, const juce::String& grooveId);
    juce::Result commitClipGroove (const juce::String& clipId);
    juce::Result removeMidiNotes (const juce::String& clipId, const juce::StringArray& noteIds);
    juce::Result setSynthSettings (const juce::String& trackId, const SynthSettings&);
    // Replaces a MIDI track's instrument in one undo step; nullopt restores the built-in synth.
    // Giving an instrument to a track playing to a MIDI port returns its output to Master.
    juce::Result setTrackInstrument (const juce::String& trackId, std::optional<EffectKind> instrument);
    // Removes a MIDI track's instrument in one undo step, as deleting it in the reference does; the
    // track's MIDI can then play to a MIDI port.
    juce::Result removeTrackInstrument (const juce::String& trackId);
    // MIDI output ports, as the reference's MIDI Ports preferences list them. Track offers a port to
    // MIDI tracks' MIDI To; Sync sends it MIDI Clock with Song Position, Start, Continue and Stop
    // while the transport plays. Kept with the engine's device settings, not the project.
    struct MidiOutputPortInfo { juce::String name; bool track = false, sync = false; bool operator== (const MidiOutputPortInfo&) const = default; };
    std::vector<MidiOutputPortInfo> midiOutputPorts() const;
    juce::Result setMidiOutputPort (const juce::String& name, bool track, bool sync);
    // A Mackie Control surface (or one in its Mackie mode), as the reference's Control Surface
    // preferences set one. Its eight strips show eight tracks from the bank's first: moving faders
    // for volume, V-Pots for pan, Rec, Solo and Mute, names on the scribble strips. The master
    // fader, the transport, Cycle and Click work too, and every change goes through the same edits
    // (and undo) as the interface's. Halftrack opens the surface's ports itself and keeps the
    // engine's input for that port closed, so the surface plays into no track. An empty input is
    // no surface. Kept with the engine's settings.
    // External Sync, after the reference: an input port's Sync switch (kept with the engine's
    // settings) lets it send MIDI Clock. With External Sync on (the control bar's EXT), the transport
    // follows it: the tempo from the clock, drawn toward its position while playing; Start from the
    // beginning, Continue, Stop, and Song Position while stopped. The tempo it sets is not an undo
    // step, and the tempo cannot be set otherwise meanwhile. It needs a single tempo, not a map.
    juce::Result setMidiInputSync (const juce::String& port, bool sync);
    bool isMidiInputSync (const juce::String& port) const;
    // An input port's Remote switch, as the reference's MIDI Ports have it (off by default, static reading of its
    // preferences): only inputs with Remote on act as remote controls, learning and driving MIDI mappings. Kept with
    // the engine's settings. handleMidiControl and handleMidiNote apply what they are given, whatever its input.
    juce::Result setMidiInputRemote (const juce::String& port, bool remote);
    bool isMidiInputRemote (const juce::String& port) const;
    // An input port's Track switch, as the reference's (on by default): off, the port plays no track, directly or through
    // All MIDI Ins, and tracks are not offered it as an input. Kept with the engine's settings.
    juce::Result setMidiInputTrack (const juce::String& port, bool track);
    bool isMidiInputTrack (const juce::String& port) const;
    juce::Result setExternalSync (bool);
    bool isExternalSync() const;
    struct ExternalClock { bool receiving = false; double bpm = 0; };
    ExternalClock externalClock() const; // Whether clock has arrived in the last half second, and its tempo.
    bool hasSyncInputs() const;           // Whether any available input has its Sync switch on.
    struct ControlSurface { juce::String input, output; bool operator== (const ControlSurface&) const = default; };
    juce::StringArray midiInputPorts() const;
    juce::Result setControlSurface (const ControlSurface&);
    ControlSurface controlSurface() const;
    int controlSurfaceBank() const; // The track the surface's first strip shows.
    // Sends the surface what it should show now; the Session also does this twenty times a second.
    void updateControlSurface();
    juce::Result showInstrumentEditor (int trackIndex);
    // Loads an audio file into the track's Sampler, switching the instrument to a Sampler first if needed (one undo step).
    juce::Result setInstrumentSample (const juce::String& trackId, const juce::File& sample);
    // Loads (or with an empty file clears) a Drum Sampler pad, switching the instrument to a Drum Sampler if needed.
    juce::Result setDrumPadSample (const juce::String& trackId, int pad, const juce::File& sample);
    juce::Result duplicateTrack (const juce::String& trackId, juce::String& duplicateId);
    // Duplicates tracks and groups, a group with everything in it, as the reference's Duplicate does:
    // the copies go as one block, in order, right after the last of them (after a group's last
    // track), in the group that one is in. Copies keep their devices, clips, sends and mixer; their
    // MIDI notes are new and links are not copied. Return and frozen tracks are refused for now.
    // duplicateIds lists the copies, groups and tracks, in order. One undo step.
    juce::Result duplicateTracks (const juce::StringArray& trackAndGroupIds, juce::StringArray& duplicateIds);
    // Whether duplicateTracks would duplicate these.
    bool canDuplicateTracks (const juce::StringArray& trackAndGroupIds) const;
    // The headers' Copy, Cut and Paste, as the reference's track header commands. Copy keeps copies of
    // tracks and groups, a group with everything in it, as Duplicate copies them. Paste inserts them,
    // as the reference's does, right before the first of the selected tracks and groups, in its group,
    // or after the other tracks with none selected; with new identities, and without sends to returns
    // the project lacks. One undo step. A selection with returns has no place for them. Cut copies,
    // then deletes as removeTracks does. Returns and frozen tracks are refused, as for Duplicate.
    // Copying leaves the project and its history alone.
    juce::Result copyTracks (const juce::StringArray& trackAndGroupIds);
    juce::Result cutTracks (const juce::StringArray& trackAndGroupIds);
    juce::Result pasteTracks (const juce::StringArray& selectedIds, juce::StringArray& pastedIds);
    bool hasTrackClipboard() const;
    bool canCutTracks (const juce::StringArray& trackAndGroupIds) const;
    // Freeze renders a track's Arrangement clips through its devices and plays the render; one undo step each.
    juce::Result setTrackFrozen (const juce::String& trackId, bool frozen);
    // Flatten replaces a frozen track's clips and devices with one audio clip of its render.
    juce::Result flattenTrack (const juce::String& trackId);
    // Bounce Track in Place, as the reference's: each selected audio or MIDI track (top-most; groups
    // and returns are left out) is frozen first if it is not, outside history. Its render then
    // replaces its Arrangement clips, cut at their edges, with a tail clip after any whose sound rings
    // on, and its devices, their automation and its take lanes go. Each active Session clip is rendered
    // through the devices into an audio clip in its slot (one loop, seamless, for a looping clip), with
    // its launch settings, follow actions and colour; deactivated ones go. A MIDI track becomes an audio
    // track. Mixer, sends, name and colour stay. One undo step, restoring the unfrozen tracks. MIDI
    // tracks without an instrument are refused, and frozen tracks with Session clips.
    juce::Result bounceTracksInPlace (const juce::StringArray& trackIds);
    bool canBounceTracksInPlace (const juce::StringArray& trackIds) const;
    // Bounce to New Track, as the reference's clip-area command: each of the tracks with an active clip
    // in the time range renders the range through its devices to a new audio track right after it, in
    // its group. The new track takes the source's mixer, sends, track delay, monitoring, crossfade
    // assignment, colour and output, with their automation, and its name with " Bounce"; the render
    // is cut at the bounced clips' edges. The source keeps its devices, and its clips, split at the
    // range's edges, are deactivated there. One undo step; newTrackIds lists the new tracks. Frozen
    // tracks and MIDI tracks without an instrument are refused when it runs, as the reference refuses
    // the latter; canBounceToNewTracks only asks for an active clip in the range, as its menu does.
    juce::Result bounceToNewTracks (const juce::StringArray& trackIds, double startSeconds, double endSeconds, juce::StringArray& newTrackIds);
    bool canBounceToNewTracks (const juce::StringArray& trackIds, double startSeconds, double endSeconds) const;
    // Bounce to New Track from Session slots, as the reference's slot command: each source track's listed
    // active Session clips are rendered through its devices into a new audio track after it, made as
    // bounceToNewTracks makes one, in the same slots and with the clips' settings, and the clips are
    // deactivated. One undo step.
    juce::Result bounceSlotsToNewTracks (const juce::StringArray& clipIds, juce::StringArray& newTrackIds);
    bool canBounceSlotsToNewTracks (const juce::StringArray& clipIds) const;
    // Groups audio and MIDI tracks and groups (not returns) into a new group, placed where the first
    // of them is: inside its group, if it is in one, as the reference nests groups. What is inside a
    // chosen group moves with it. Launching or stopping a group acts on every track inside it.
    juce::Result groupTracks (const juce::StringArray& trackAndGroupIds, juce::String& groupId);
    // Whether groupTracks would group these, as the reference's Group Tracks command is enabled.
    bool canGroupTracks (const juce::StringArray& trackAndGroupIds) const;
    // Clear All Envelopes, as the reference's header command: removes the selected tracks' and groups'
    // own Arrangement automation (mixer, sends, devices; a frozen track's mixer only) and their
    // Arrangement clips' envelopes for the same controls, take lanes' included, in one undo step.
    // Tracks in a selected group and Session clips keep theirs.
    juce::Result clearAllEnvelopes (const juce::StringArray& trackAndGroupIds);
    // Whether a selected track or group has Arrangement automation for clearAllEnvelopes to clear.
    bool canClearAllEnvelopes (const juce::StringArray& trackAndGroupIds) const;
    // A track's, group's, clip's or scene's own info text, as the reference's Edit Info Text gives one:
    // the Info view shows it while pointing at the track's header, the clip or the scene. Empty clears
    // it. Saved; one undo step.
    juce::Result setInfoText (const juce::String& id, const juce::String& text);
    // Gives tracks and groups a colour, opaque, as the reference's header colour grid does; one undo step.
    // As the reference's clips keep the colour they were made with, a recoloured track's clips without
    // a colour of their own keep the one they showed.
    juce::Result setTrackColours (const juce::StringArray& trackAndGroupIds, juce::Colour);
    // The Main's colour (Snapshot::mainColour), as the reference's Main track takes one from its header's colour
    // grid; opaque, one undo step.
    juce::Result setMainColour (juce::Colour);
    // Assign Track Color to Clips, as the reference's header command: the tracks in a chosen group take
    // its colour, then the chosen tracks' and those tracks' clips show their track's colour again,
    // Arrangement clips (main lane) from the Arrangement, Session clips from the Session view. One
    // undo step.
    juce::Result assignTrackColourToClips (const juce::StringArray& trackAndGroupIds, bool arrangement);
    juce::Result ungroupTracks (const juce::String& groupId);
    // Moves tracks and groups into a group (empty for the top level), before a track or group there
    // (empty for its end, before the returns), as dragging headers does in the reference. Their
    // contents move with groups. A group cannot move into itself. Returns move only among the returns
    // (before one, or after the last with no place given), and other tracks stay before them. A group
    // the move empties stays, empty, as the reference's does. One undo step.
    juce::Result moveTracks (const juce::StringArray& trackAndGroupIds, const juce::String& groupId, const juce::String& beforeId);
    // Copies tracks and groups to a place given as moveTracks takes it, as a copying drag of headers
    // does in the reference: with new identities, as Duplicate copies them, and a group may be copied
    // into itself. Returns and frozen tracks are refused, as for Duplicate. One undo step.
    juce::Result copyTracksTo (const juce::StringArray& trackAndGroupIds, const juce::String& groupId, const juce::String& beforeId, juce::StringArray& copiedIds);
    // As renameTrack.
    juce::Result renameGroup (const juce::String& groupId, const juce::String& name);
    juce::Result setGroupGain (const juce::String& groupId, float decibels);
    juce::Result setGroupPan (const juce::String& groupId, float pan);
    juce::Result setGroupMute (const juce::String& groupId, bool);
    juce::Result setGroupSolo (const juce::String& groupId, bool);
    juce::Result setGroupFolded (const juce::String& groupId, bool);
    // A group's clip slot launches its members' clips in that scene on the global grid; members without one stop.
    juce::Result launchGroupSlot (const juce::String& groupId, int sceneIndex);
    juce::Result stopGroup (const juce::String& groupId);
    juce::Result moveTrack (const juce::String& trackId, int destinationIndex);
    juce::Result removeTrack (int trackIndex);
    // Deletes tracks and groups, a group with everything in it, as the reference's Delete does. Sends
    // to a deleted return go, and plug-ins taking their sidechain from a deleted track keep it without
    // a source. As the reference's Delete is enabled, a deletion led by a track or group may not leave
    // a group without tracks, or the project without tracks besides returns. One undo step.
    juce::Result removeTracks (const juce::StringArray& trackAndGroupIds);
    // Whether removeTracks would delete these.
    bool canRemoveTracks (const juce::StringArray& trackAndGroupIds) const;
    // Linked-track editing, after the reference's: Arrangement edits on a linked track apply to the
    // other tracks in its link. Moving a clip in time, trimming, deleting or (de)activating it does
    // the same to the clips on the linked tracks that start and end with it (within 1 ms); a split
    // cuts each linked track's clip at that time; fades change on linked audio clips whose fades
    // start where the edited one's did, which keep their own gain; time-selection edits include the
    // linked tracks; arming or disarming covers the linked tracks that have an input; and take lanes
    // are inserted, deleted, renamed and comped by their position on every linked track. Each edit
    // and its linked edits are one undo step, refused whole when a linked part cannot be done.
    // Linking the given audio and MIDI tracks makes them one link of their own, taking them out of
    // any they were in; unlinking takes tracks out. A link left with one track ends.
    juce::Result linkTracks (const juce::StringArray& trackIds, juce::String& linkId);
    juce::Result unlinkTracks (const juce::StringArray& trackIds);
    juce::Result importAudio (const juce::File&, int trackIndex = -1, double startSeconds = 0);
    // Imports a movie, after the reference: its sound becomes an audio clip (a new track's, by default,
    // named after the movie) that keeps the movie, so its picture plays with it in the Video window
    // and can be exported with the mix. The movie and its sound are collected into the project. A
    // video clip plays at its own speed: it is not warped or reversed. One undo step. Movies are
    // supported on macOS.
    juce::Result importVideo (const juce::File& movie, int trackIndex = -1, double startSeconds = 0);
    // The movie frame shown at a time: the first video clip there, track by track, that is active.
    struct VideoFrame { juce::File movie; double seconds = 0; juce::String clipId; };
    std::optional<VideoFrame> videoAt (double seconds) const;
    juce::Result setAudioClipSettings (const juce::String& clipId, const AudioClipSettings&);
    juce::Result setAudioClipReversed (const juce::String& clipId, bool reversed);
    // Arrangement clips may turn warping off; Session slots always follow the tempo.
    juce::Result setAudioClipWarp (const juce::String& clipId, const WarpSettings&);
    // Replaces a warped audio clip's warp markers, which must increase in both source time and beat
    // and lie within the source; an empty list removes them. One undo step. Turning warp off keeps
    // them for when it is turned back on.
    juce::Result setAudioClipWarpMarkers (const juce::String& clipId, const std::vector<WarpMarker>&);
    // The transients in an audio clip's source, in source seconds, as Beats warping finds them: where
    // the clip view shows them and a double-click pins a warp marker. The first ten minutes are read
    // once while the file is unchanged.
    std::vector<double> audioClipTransients (const juce::String& clipId);
    // Warp From Here (Straight) and Warp N BPM From Here, as the reference's (static reading of its code): from a point
    // of a warped clip's source, the clip keeps its markers before the point, takes one exactly at the point where its
    // audio already plays, loses those after it, and plays at one steady tempo from there: the tempo found from its
    // content, on a 0.02 BPM grid, or with `bpm`, exactly that (the project's tempo for Warp N BPM From Here). It keeps
    // its place and length. Refused when no steady beat is found. One undo step.
    juce::Result warpFromHere (const juce::String& clipId, double sourceSeconds, std::optional<double> bpm = std::nullopt);
    // Warp as N-Bar Loop, as the reference's: the whole sample becomes that many bars of the project meter (beats with
    // inBeats), with no markers, looping from its start. One undo step.
    juce::Result warpAsLoop (const juce::String& clipId, int count, bool inBeats = false);
    // Warp Selection as N-Bar Loop, as the reference's (static reading of its code): the audio between two points of the
    // source becomes that many bars (beats with inBeats), looped, at the tempo that fits them, at most 999 BPM. The
    // reference puts the selection's start at beat 1.1.1; Halftrack's clips keep their source's start on the first beat,
    // so the loop and start lie where the selection plays, with no markers. Refused below 20 BPM. One undo step.
    juce::Result warpSelectionAsLoop (const juce::String& clipId, double fromSeconds, double toSeconds, int count, bool inBeats = false);
    // The length the reference's Warp as Loop offers for a sample of that many beats: 1, 2, 4 or 8 bars, then multiples
    // of 8 up to 64, then whole bars; in beats when that is shorter than a bar.
    struct LoopLength { int count = 1; bool beats = false; bool operator== (const LoopLength&) const = default; };
    static LoopLength loopLengthFor (double beats, double beatsPerBar);
    // Moves a warped clip's markers, found by their source seconds, by a number of beats, as the reference's drags and
    // arrow keys move them (static reading of its code): their audio stays, and the move is cut short so that each
    // segment between a moved marker and one that stays plays at 5 to 999 BPM; a move cut to nothing changes nothing.
    // The start at (0, 0) does not move. One undo step, or part of the current gesture.
    juce::Result moveWarpMarkers (const juce::String& clipId, const std::vector<double>& sourceSeconds, double deltaBeats);
    // Deletes a warped clip's markers, found by their source seconds, as the reference's Delete does (static reading of
    // its code): when the last goes, the audio after the new last marker keeps the tempo it had up to the deleted one,
    // which becomes the clip's tempo (within 20 to 999 BPM). The clip keeps its place, length and loop in beats. One
    // undo step.
    juce::Result deleteWarpMarkers (const juce::String& clipId, const std::vector<double>& sourceSeconds);
    juce::Result setAudioClipRange (const juce::String& clipId, double startSeconds, double lengthSeconds, double sourceOffsetSeconds);
    // Where a MIDI or warped audio clip's content starts and its loop, in content beats. Looping,
    // the content plays from the start into the loop and round it for as long as the clip lasts;
    // the start must lie in the loop (the reference also allows one before it). Unlooped, it plays
    // from the start for the clip's length, and a warped audio clip ends with its source. A Session
    // clip unlooped plays once, from its start to where its loop ended. The clip keeps its place.
    // One undo step.
    juce::Result setClipLoop (const juce::String& clipId, const ClipLoop&, double contentStartBeat);
    // Duplicate Loop, as the reference's Duplicate does on a MIDI clip's selected loop (its manual's Clip View chapter): the
    // loop doubles, its notes and controller points copied into the new half, and what lies after the loop moves on by
    // its length, keeping its place after the loop's end. A Session clip lengthens with its loop. One undo step.
    juce::Result duplicateClipLoop (const juce::String& clipId);
    // Places an Arrangement MIDI or warped audio clip's edges in project beats (a Session clip's at 0,
    // setting its length), with the content beat
    // heard at its start: moving the start edge and that beat together trims the clip without
    // moving its content. A looped clip lasts as long as it is made, repeating its loop; an unlooped
    // warped audio clip ends with its source. One undo step.
    juce::Result setClipBeats (const juce::String& clipId, double startBeat, double lengthBeats, double contentStartBeat);
    juce::Result splitAudioClip (const juce::String& clipId, double atSeconds, juce::String& rightClipId);
    // Splits an unlooped Arrangement MIDI clip; notes crossing the split become two notes and each
    // controller's value at the split starts the right-hand clip.
    juce::Result splitMidiClip (const juce::String& clipId, double atSeconds, juce::String& rightClipId);
    // Arrangement time-selection edits on the given tracks, each one undo step. Split cuts clips at
    // both edges; Delete removes the material inside; Duplicate copies it to just after the
    // selection, replacing what was there. Clips crossing an edge must be splittable there.
    juce::Result splitRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds);
    juce::Result deleteRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds);
    juce::Result duplicateRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds);
    // Crop, after the reference's (0x10379e2cc): each clip the selection reaches into loses what lies
    // outside it; clips wholly inside or outside it are left alone. canCropRange says whether a clip
    // reaches past the selection. One undo step.
    juce::Result cropRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds);
    bool canCropRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds) const;
    // Reverse, after the reference's (0x10379e774): the selection's edges split its clips, then each clip
    // inside it plays backwards: an audio clip its audio, a MIDI clip its notes mirrored in time within
    // the content it shows (its loop, when looped). One undo step.
    juce::Result reverseRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds);
    // Each listed clip, Arrangement or Session, takes the colour as its own, as the reference's clip
    // colour grid gives it (undo sManeuverSetClipColor). One undo step.
    juce::Result setClipColours (const juce::StringArray& clipIds, juce::Colour);
    // A time selection's clipboard, after the reference's Copy and Paste of selected time. Copying
    // keeps what the selected tracks hold in the range, their audio kept apart from the project;
    // cutting also deletes it, as Delete Selection does. Pasting places it from a track onward at a
    // time, one track of the same kind (audio or MIDI) for each copied track in order, replacing
    // what was there, as one undo step. Clips crossing the range must split there, as for Split.
    // A clip copy clears it, and it clears a clip copy.
    // With `onlyClips`, just those clips are kept (and cut), without the tracks' automation: the
    // reference's copy of selected clips.
    juce::Result copyRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds, bool cut = false, const juce::StringArray& onlyClips = {});
    bool hasRangeClipboard() const;
    double rangeClipboardLength() const;
    int rangeClipboardTracks() const;
    juce::Result pasteRange (const juce::String& firstTrackId, double startSeconds);
    // Consolidate replaces each track's material in the selection with one clip spanning it: MIDI
    // clips join into one MIDI clip, and audio clips render (without devices) into a new file in
    // the project's Assets. Tracks without clips in the selection are left alone.
    juce::Result consolidateRange (const juce::StringArray& trackIds, double startSeconds, double endSeconds, juce::StringArray& newClipIds);
    // Insert Silence: everything at or after start moves later by length across all tracks, locators
    // and automation; clips crossing start split (audio) or open a gap between their notes (MIDI).
    juce::Result insertTime (double startSeconds, double lengthSeconds);
    // Delete Time: removes [start, start + length) everywhere and moves later material earlier.
    // Both move the loop brace with the time, as the reference's transport does, outside the undo step.
    juce::Result deleteTime (double startSeconds, double lengthSeconds);
    // The reference's other time commands, each across every track but the returns and one undo
    // step. Cut Time copies the time to the range clipboard and deletes it, as Delete Time does.
    // Paste Time inserts the clipboard's length at a time, as Insert Silence does, and pastes it
    // there from a track onward. Duplicate Time inserts a copy of [start, end) just after it,
    // leaving the clipboard as it was.
    juce::Result cutTime (double startSeconds, double lengthSeconds);
    juce::Result pasteTime (const juce::String& firstTrackId, double atSeconds);
    juce::Result duplicateTime (double startSeconds, double endSeconds);
    juce::Result duplicateAudioClip (const juce::String& clipId, juce::String& duplicateId);
    // Preferences, after the reference's Record, Warp & Launch settings: whether arm and solo clicks
    // are exclusive (Cmd/Ctrl-click then adds), the warp mode clips get (Session clips always, and
    // Arrangement samples over 30 seconds when Auto-Warp Long Samples is on), and new Session
    // clips' launch mode and grid. Kept in a versioned file beside the engine's settings, saved
    // atomically; a missing file gives the defaults, an older version gains them for new settings,
    // and an unreadable one is set aside, keeping the defaults, with the reason reported.
    // Takeover Mode, the reference's MIDI preference (static reading of its code; None by default): what a controller
    // mapped in an absolute mode does to a control whose value differs from the controller's position. None jumps the
    // control to the controller. Pick-Up and Value Scaling follow a controller already in step with the control;
    // otherwise Pick-Up waits until the controller passes the control's value, and Value Scaling moves the value toward
    // the end the controller moves to, in proportion, so both reach it together.
    enum class TakeoverMode { none, pickUp, valueScaling };
    struct Preferences
    {
        bool exclusiveArm = true, exclusiveSolo = true;
        WarpMode defaultWarpMode = WarpMode::stretch;
        bool autoWarpLongSamples = false;
        LaunchMode defaultLaunchMode = LaunchMode::trigger;
        ClipQuantisation defaultLaunchQuantisation = ClipQuantisation::global;
        // The interface's look: the theme (0 Dark, 1 Light, 2 High Contrast) and the display zoom.
        int theme = 0;
        static constexpr int themeCount = 3;
        int zoomPercent = 100; // 50-200, in steps of 25.
        // Driver Error Compensation, after the reference's: recordings move this much earlier, -200 to
        // 200 ms, for a driver that reports its latency wrongly.
        double driverErrorCompensationMs = 0;
        // Follow Behavior, after the reference's: Page turns the view a page as the play head leaves
        // it; Scroll keeps the play head in the view's middle and scrolls continuously.
        bool scrollFollow = false;
        // Start Recording on Scene Launch, after the reference's (off by default): launching a scene
        // also records into its empty slots on armed tracks.
        bool startRecordingOnSceneLaunch = false;
        // Session Automation Recording in armed tracks only, as the reference's preference (on by default, static reading):
        // off, Session automation is recorded into the playing Session clip of any track (see setAutomationArm).
        bool sessionAutomationArmedOnly = true;
        // Plug-In Sources, after the reference's Plug-Ins settings: Audio Units (macOS), the VST3
        // system folders, and a custom VST3 folder when its switch is on.
        bool useAudioUnits = true, useVst3SystemFolders = true, useVst3CustomFolder = false;
        // Create Fades on Clip Edges, after the reference's (on by default): new audio clips, and the
        // edges a split makes, get default fades.
        bool createFadesOnClipEdges = true;
        // The metronome's sound, kept with the preferences as the reference keeps its metronome's.
        MetronomeSound metronomeSound = MetronomeSound::classic;
        // The count-in, in bars (0, 1, 2 or 4), an application setting as the reference's is; it is
        // also shown, and set, in MetronomeSettings.
        int countInBars = 0;
        // Start Playback with Record, after the reference's (on): Record pressed while stopped starts
        // playback too. Off, it waits, lit, until Play or a Session launch starts the transport.
        bool startPlaybackWithRecord = true;
        // Start Playback with Tap Tempo, after the reference's (on): a bar of taps while stopped starts
        // playback at the tapped tempo, a beat after the last tap.
        bool startPlaybackWithTapTempo = true;
        // Select on Launch and Select Next Scene on Launch, after the reference's (both on): a clip or
        // scene launched from a mapped control is selected, and a scene launched from the keys or a
        // mapped control moves the selection to the next scene.
        bool selectOnLaunch = true, selectNextSceneOnLaunch = true;
        juce::String vst3CustomFolder;
        // The Preferences window's tab, by the reference's id ("audio", "midi"...), which opens next time
        // as the reference's window remembers its tab.
        juce::String preferencesTab;
        // The browser's Places, after the reference's user folders: the folders added with Add Folder
        // to Browser, in the order added, as absolute paths. A folder that is gone keeps its place
        // until it is located again or removed.
        juce::StringArray userFolders;
        // File > Open Recent Project: projects opened and saved, the latest first, as absolute paths.
        juce::StringArray recentProjects;
        // Options > Lock Envelopes, an application setting as the reference's is (its song preference
        // data, off by default): automation stays at its place in the song instead of moving with clips.
        bool lockEnvelopes = false;
        // View > Full Height Browser, after the reference's (off): off, the detail view spans the
        // window under the browser; on, the browser runs down beside it.
        bool fullHeightBrowser = false;
        // Draw Mode with Pitch Lock, after the reference's (its song preference data, off): Draw Mode draws notes
        // at one pitch, and Option draws them melodically, the other way round from its default.
        bool drawWithPitchLock = false;
        // Permanent Scrub Areas, after the reference's (its song preference data, `mpPreferScrubbing`, on): a click in
        // the Arrangement's scrub area scrubs. Off, a click there places the insert marker, and a Shift-click there or
        // on the bar numbers scrubs, as its manual says (section 6.3).
        bool permanentScrubAreas = true;
        // Theme & Colors' Track and Clip Colors, after the reference's (its manual, section 2.3.2, and its song
        // preference data): Auto-Assign Track Colors (on) steps new tracks through the project's colour
        // sequence, and off gives them Default Track Color, a palette index (0); Reduced Automatic Colors (off)
        // steps through the reference's 11 colourblind-friendly colours instead; and the Clip Color toggle,
        // Random (off, giving the track's colour), gives new clips random colours from the sequence.
        bool autoAssignTrackColours = true, reducedAutomaticColours = false, randomClipColours = false;
        int defaultTrackColour = 0;
        // The computer MIDI keyboard (KEYS) and Options > Scale Highlighting (K), which the reference keeps with
        // its song preference data, both off at first: they come back as they were left.
        bool computerMidiKeyboard = false, highlightScale = false;
        TakeoverMode takeoverMode = TakeoverMode::none;
        bool showHelpView = true;
        bool automationArm = true; // Application-wide. The transport control writes this preference.
        bool operator== (const Preferences&) const = default;
    };
    // The audio device's latency as it reports it, with Driver Error Compensation. Recordings are placed
    // earlier by the overall latency, so what was heard is recorded where it played.
    struct AudioLatency
    {
        double inputMs = 0, outputMs = 0, compensationMs = 0;
        double overallMs() const noexcept { return inputMs + outputMs + compensationMs; }
    };
    AudioLatency audioLatency() const;
    static constexpr int preferencesVersion = 1;
    Preferences preferences() const;
    // Preferences belong to the application: changing them tells listeners, and leaves the project unchanged.
    juce::Result setPreferences (const Preferences&);
    // Every setting back to its default; the browser's user folders and the recent projects stay.
    juce::Result resetPreferences();
    // Remembers the Preferences window's tab, an application setting, not a change to the project.
    void setPreferencesTab (const juce::String&);
    juce::File preferencesFile() const;
    // Why the preferences file could not be read when the Session started, or empty.
    juce::String preferencesProblem() const;
    // Slice to New MIDI Track, after the reference's: a new MIDI track after the clip's plays the
    // clip's audio through a Drum Rack with one pad per slice from C1 (note 36) up, from a MIDI clip
    // in the clip's place with a note per slice. Slices begin at the clip's transients, at its warp
    // markers, or at every division of its beats, and play at the source's own speed. At most 128
    // slices; the clip must be an unwarped or marker-free warped Arrangement clip, unless slicing
    // by markers. One undo step.
    enum class SliceBy { transients, warpMarkers, sixteenth, eighth, quarter, half, bar };
    juce::Result sliceToNewMidiTrack (const juce::String& clipId, SliceBy, juce::String& trackId);
    // Convert Harmony, Melody and Drums to New MIDI Track, as the reference's (its manual, chapter 13): a new MIDI
    // track after the clip's plays the notes found in the clip's audio, from a MIDI clip in the clip's place,
    // through Halftrack's synthesizer, or for drums a Drum Rack of Halftrack's own kick, snare and hi-hat (written
    // to the project's media) on C1, D1 and F#1. The audio is divided at its transients, and the analysis is
    // Halftrack's own (src/AudioToMidi.h). The clip must be an unlooped, unreversed Arrangement clip, unwarped or
    // warped without markers, as for slicing. Refused when no notes are found. One undo step.
    enum class ConvertKind { harmony, melody, drums };
    juce::Result convertToNewMidiTrack (const juce::String& clipId, ConvertKind, juce::String& trackId);
    // Typed application clipboard. Copy retains independent media before Cut removes anything.
    juce::Result copyMidiClip (const juce::String& clipId, bool cut = false);
    bool hasMidiClipClipboard() const;
    juce::Result pasteMidiClip (const juce::String& trackId, double startSeconds, juce::String& pastedId);
    juce::Result duplicateMidiClip (const juce::String& clipId, juce::String& duplicateId);
    juce::Result copyAudioClip (const juce::String& clipId, bool cut = false);
    bool hasAudioClipClipboard() const;
    juce::Result pasteAudioClip (const juce::String& trackId, double startSeconds, juce::String& pastedId);
    // A move along the clip's own track takes its automation along, as the reference's does unless Lock
    // Envelopes is on: the clip's span of the track's envelopes goes with it, replacing what is where it
    // lands. A move to another track leaves the automation. A drag passes withAutomation false on its
    // way and calls moveAutomationWithClips once at its end.
    juce::Result moveMidiClip (const juce::String& clipId, const juce::String& destinationTrackId, double startSeconds, bool withAutomation = true);
    juce::Result moveAudioClip (const juce::String& clipId, const juce::String& destinationTrackId, double startSeconds, bool withAutomation = true);
    juce::Result moveClip (int trackIndex, int clipIndex, double startSeconds);
    // The automation under clips that a drag has moved by offsetSeconds along their tracks, and their
    // linked clips', moved after them in one go, or copied for a copying drag. Nothing while Lock
    // Envelopes is on.
    juce::Result moveAutomationWithClips (const juce::StringArray& clipIds, double offsetSeconds, bool copy = false);
    // A copy of an Arrangement audio or MIDI clip at a time on a track of its kind, as a copying drag
    // leaves; a MIDI clip keeps its beats, as a move does. One undo step.
    juce::Result copyClipTo (const juce::String& clipId, const juce::String& destinationTrackId, double startSeconds, juce::String& copyId);
    juce::Result removeClip (int trackIndex, int clipIndex);
    // A Session clip's or scene's Follow Action, one undo step each (see FollowSettings).
    juce::Result setClipFollowAction (const juce::String& clipId, const FollowSettings&);
    juce::Result setSceneFollowAction (const juce::String& sceneId, const FollowSettings&);
    // Enable Follow Actions Globally. Off, starting clips and scenes plan no Follow Action; one already planned still plays.
    void setFollowActionsEnabled (bool);
    // For tests: every track's and the scenes' Follow Action draws start from this state, as the reference's do from
    // seeds it chooses.
    void seedFollowActions (std::uint32_t);
    juce::Result setClipActive (const juce::String& clipId, bool active);
    juce::Result renameClip (const juce::String& clipId, const juce::String& name);
    // Track names, as the reference's (static reading of its code). A track without a name of its
    // own shows an automatic one: its number in the track list (groups and grouped tracks counted,
    // returns not), "-", and a MIDI track's first instrument's name, else the name of the first clip
    // it was given (unless that is only the type word or a number and the type word), else Audio,
    // MIDI or Group. A return shows its letter (A, B, ...), "-", and its own name or its devices'
    // names joined with " | ", or Return. A name of its own is shown as it is, a leading run of #
    // becoming the track's number, padded with zeros to the run's length. Renaming trims the name;
    // an empty name, or the automatic name itself, makes it automatic again. One undo step.
    juce::Result renameTrack (int trackIndex, const juce::String&);
    // A track's height in the Arrangement, saved with the project outside the undo history, as the
    // reference saves its tracks' heights; 0 restores the default.
    static constexpr int minimumTrackHeight = 20, maximumTrackHeight = 600;
    juce::Result setTrackHeight (const juce::String& trackId, int pixels);
    // A track's or group's column width in the Session, saved the same way, as the reference saves
    // its tracks' Session widths (ViewStateSessionTrackWidth); 0 restores the default.
    static constexpr int minimumSessionWidth = 60, maximumSessionWidth = 400;
    juce::Result setSessionWidth (const juce::String& trackOrGroupId, int pixels);
    // Folding a track shows only its header strip in the Arrangement; saved the same way.
    juce::Result setTrackFolded (const juce::String& trackId, bool folded);
    juce::Result setMasterGain (float decibels);
    juce::Result setMasterPan (float pan);
    juce::Result setTrackCrossfade (const juce::String& trackId, CrossfadeAssign);
    // Track Delay moves a track's output (after its devices, before its sends and mixer) from
    // -1000 ms to +1000 ms; negative delays use the engine's delay compensation.
    static constexpr double maximumTrackDelayMs = 1000;
    juce::Result setTrackDelay (const juce::String& trackId, double milliseconds);
    // Track Delay in samples, as the reference's unit toggle sets it (its manual, section 18.7): a whole
    // number of samples from -192000 to +192000, played as at most a second at the running rate.
    // Setting one switches the track's unit to samples; switching the unit keeps the delay heard at the
    // running rate. Each is one undo step.
    static constexpr double maximumTrackDelaySamples = 192000;
    juce::Result setTrackDelaySamples (const juce::String& trackId, double samples);
    juce::Result setTrackDelayInSamples (const juce::String& trackId, bool samples);
    juce::Result setCrossfader (float position);
    static constexpr int crossfadeCurveCount = 7;
    static juce::String crossfadeCurveName (CrossfadeCurve);
    // The project's crossfader curve, one undo step, kept with the project.
    juce::Result setCrossfadeCurve (CrossfadeCurve);
    // A side's crossfade factor at a fader position, along a curve, as the reference computes it (static
    // reading of its code): its curve sampled into a table at 129 positions across the fader, read
    // between them. Unity for an unassigned side. Transition's factor scales the side's fader position
    // before its volume law; the others' scale its gain.
    static float crossfadeGain (CrossfadeAssign, float position, CrossfadeCurve = CrossfadeCurve::constantPower);
    juce::Result setMasterVolumeAutomation (const AutomationLane&);
    juce::Result setTrackGain (int trackIndex, float decibels);
    juce::Result setTrackPan (int trackIndex, float pan);
    // Split Stereo pan mode, after the reference's (static reading of its code): a track's or group's
    // mixer pans its left and right input channels on their own, with Left Split Stereo and Right
    // Split Stereo (-1 to 1, at first hard left and hard right) in place of its pan. Switching blends
    // the two over 75 samples. The ids name tracks or groups, all switched in one undo step, as the
    // reference switches every selected track. Mixers from projects older than Halftrack's own mixer
    // cannot switch.
    juce::Result setPanMode (const juce::StringArray& trackOrGroupIds, bool split);
    juce::Result setTrackSplitPan (int trackIndex, bool right, float pan);
    juce::Result setGroupSplitPan (const juce::String& groupId, bool right, float pan);
    // Selection linking, after the reference's (static reading of its code): with two or more
    // tracks selected, moving one selected track's volume, pan, split pans, a send or its activator
    // moves the same control of the other selected tracks, from the interface, MIDI, keys or a
    // control surface alike. Volume and sends move by the same decibels, the pans by the same
    // amount (among tracks in the same pan mode), and the activator takes the same state. Offsets
    // count from where the controls stood at their first linked move since the selection changed,
    // so a control held at an end of its travel gets its offset back. The moves are one undo step.
    // Automation playback is not linked. The interface reports its selection here.
    void setSelectedTracks (const juce::StringArray& trackIds);
    // A track's mixer control back to its default, as a double-click resets it: "volume" (0 dB),
    // "pan" (the centre), "leftsplit" and "rightsplit" (hard left and right) or "send:<return>"
    // (Off). Every linked track takes the same default.
    juce::Result resetTrackControl (int trackIndex, const juce::String& control);
    // Atomic, strictly ordered beat points. Empty points restore manual control.
    juce::Result setTrackAutomation (const juce::String& trackId, AutomationTarget, const AutomationLane&);
    // Routes a track's or group's output, as the reference's Audio To does: a track or group in a group
    // plays into it, or leaves it for Main, Sends Only, another track or an external output; returns
    // play into Main, Sends Only, a track or an external output. A route that would lead back into the
    // track, through outputs, groups, sends, track inputs or sidechains, is refused. One undo step.
    // As the reference's grouping does (0x1024bdbf8), a track moved into a group from Main plays into
    // it, and one leaving every group goes back to Main from its group; other outputs are kept.
    juce::Result setTrackOutput (const juce::String& trackId, const TrackOutput&);
    // The audio tracks a track's or group's output can go to, in order.
    juce::StringArray outputDestinations (const juce::String& trackId) const;
    // Audio From another track: its audio becomes this audio track's input, monitored and recorded
    // like any input. Sources are the tracks with audio output that this one does not feed, so
    // routes cannot loop. The tap is taken before the source's effects (after an instrument),
    // after them, or after its mixer.
    juce::StringArray inputSources (const juce::String& trackId) const;
    juce::Result setTrackInputTrack (const juce::String& trackId, const juce::String& sourceTrackId, InputTap = InputTap::postMixer);
    // Automates one native device control (by parameter index) with values in the control's own units,
    // or one of an external plug-in's parameters (by its index in pluginParameters) with values 0-1.
    juce::Result setDeviceAutomation (const juce::String& pluginId, int parameter, const AutomationLane&);
    // An external plug-in's automatable parameters in order, with normalised 0-1 values and the
    // plug-in's own text. Empty for an unknown id, a native device or a missing plug-in.
    struct PluginParameterInfo { juce::String name, text; float value = 0; };
    std::vector<PluginParameterInfo> pluginParameters (const juce::String& pluginId) const;
    // Configure, after the reference: the hosted plug-in parameters its device panel shows as
    // controls, which can be MIDI mapped. They are kept by the plug-in's own parameter IDs, so each
    // follows its parameter if a version of the plug-in reorders them. At most 128; one undo step.
    static constexpr int maximumConfiguredParameters = 128;
    juce::Result setPluginConfiguration (const juce::String& pluginId, const std::vector<int>& parameters);
    // Tracks a hosted plug-in's sidechain may take audio from: the audio and MIDI tracks other than
    // its own and the returns, minus those its track's audio reaches, which would feed back.
    juce::StringArray sidechainSources (const juce::String& pluginId) const;
    // Sets a hosted plug-in's sidechain as one undo step. The plug-in needs an auxiliary input; the
    // source, if any, must be one of sidechainSources. A sidechain that is on without a source hears nothing.
    juce::Result setPluginSidechain (const juce::String& pluginId, const SidechainSettings&);
    // Sets a hosted plug-in parameter (by index in pluginParameters) to a 0-1 value. Like a device
    // control, it is recorded while automation is captured and otherwise overrides its automation.
    juce::Result setPluginParameterValue (const juce::String& pluginId, int parameter, float value);
    // The hosted plug-in's own parameter behind one of pluginParameters, as its editor changes it. A
    // change there inside the editor's gesture is recorded while automation is captured, and
    // otherwise overrides its automation, as setPluginParameterValue's are.
    juce::AudioProcessorParameter* hostedPluginParameter (const juce::String& pluginId, int parameter);
    // Sets a clip's envelope for its target and mode as one undo step; no points removes it.
    juce::Result setClipEnvelope (const juce::String& clipId, const ClipEnvelope&);
    // Automation Arm, after the reference. While it is on and Session Record runs, moving a track's volume or pan, or a
    // control of a device directly on it, writes the automation envelope of the Session clip the track overdubs (with
    // sessionAutomationArmedOnly off, of any Session clip it plays) where the clip is in its loop: a mouse move until
    // release, others holding their value to the loop's end. While it is on and the transport records, moving a track's
    // volume or pan, the master volume or a native device control writes that lane at the playhead:
    // while an edit gesture holds the control (then the earlier automation resumes), or until recording
    // stops. Otherwise, moving a control whose lane plays automation overrides the lane: it stops
    // reading until reEnableAutomation, which re-enables every overridden lane in one undo step.
    juce::Result setAutomationArm (bool);
    juce::Result reEnableAutomation();
    // The lanes a move has switched off, by key: "master", "mixer:<track>:<control>" (volume, pan, leftsplit or rightsplit),
    // "send:<track>:<return>" or "device:<plugin>:<parameter>".
    juce::StringArray overriddenAutomation() const;
    // One control's Re-Enable Automation, as its context menu offers it: that lane plays again, one undo step. A lane
    // that is not switched off is left alone.
    juce::Result reEnableAutomation (const juce::String& laneKey);
    // Delete Automation, as a control's menu and Cmd+Backspace offer it in the reference: the control's Arrangement lane and
    // its clips' automation envelopes go, so it holds its value. One undo step; with nothing to delete, nothing changes.
    juce::Result deleteAutomation (const juce::String& laneKey);
    // Whether a control has automation to delete: points in its lane or in a clip's automation envelope.
    bool hasAutomation (const juce::String& laneKey) const;
    // Punch-In and Punch-Out, after the reference: the loop brace marks the punch range whether or not
    // the loop plays. With Punch-In on, Arrangement recording keeps only what arrives from the loop
    // start; with Punch-Out on, only what arrives before the loop end. Recorded clips are trimmed to
    // the range when recording stops (audio keeps its timing), and captured automation respects it.
    juce::Result setPunchIn (bool);
    juce::Result setPunchOut (bool);
    // MIDI mappings, after the reference's MIDI Map Mode. A controller (a CC on a channel) drives one
    // target and a target has at most one controller: a track's volume or pan ("mixer:<track>:volume"
    // or ":pan"), a send ("send:<track>:<return>"), the master volume ("master") or a native device
    // control ("device:<plugin>:<index>").
    // The controller's 0-127 moves the control's fader or knob position between minimum and maximum,
    // in the control's own units. Every enabled MIDI input acts as a remote control.
    // While a learn target is set, the next controller maps to it (replacing the target's mapping and
    // the controller's previous one) and moves nothing. An empty target ends learning.
    // As the reference's learning (static reading of its code), a controller value repeated from its last makes the
    // mapping relative by the value (1 Signed Bit, 63 BinOffset, 127 2's Comp., 65 Signed Bit 2), and a controller 32
    // from the one the target has on the channel makes the pair Absolute (14bit); a mode a repeat changes on the same
    // controller changes outside the undo history, as the reference's does.
    juce::Result setMidiLearnTarget (const juce::String& target);
    juce::Result removeMidiMapping (const juce::String& target);
    juce::Result setMidiMappingRange (const juce::String& target, float minimum, float maximum);
    // A controller mapping's map mode, chosen; one undo step. Absolute (14bit) needs a controller from 0 to 95, so its
    // fine half, 32 above, exists. A note's mapping keeps Absolute.
    juce::Result setMidiMappingMode (const juce::String& target, MapMode);
    // A controller change, as it arrives from a MIDI input (by its name; empty for one not named). Moves from one
    // controller are one undo step until it rests for half a second. As in the reference, each input remembers each
    // controller's last value, which Takeover Mode compares with the control's (see TakeoverMode); a continuous
    // control takes it over, while switches, choices and buttons always follow the controller.
    juce::Result handleMidiControl (int channel, int controller, int value, const juce::String& port = {});
    // A note, as it arrives from a MIDI input; velocity 0 is its note-off. While learning, a note-on
    // maps the note as a controller would. As in the reference, a mapped note presses a clip slot
    // with its note-on and releases it with its note-off (following the clip's Launch Mode), presses
    // any other button with its note-on, and moves a control as a key does (see handleMappedKey). Mapped
    // notes and controllers, and every note and controller while one is being learned, stop acting
    // as track input.
    juce::Result handleMidiNote (int channel, int note, int velocity);
    // A target's range in its own units, or nothing for an unknown target or a button.
    std::optional<std::pair<float, float>> midiTargetRange (const juce::String& target) const;
    // Buttons can be mapped too, as in the reference: a track's activator, solo, arm and clip stop
    // ("track:<track>:mute", ":solo", ":arm", ":stop"), a clip slot ("slot:<track>:<scene id>"), a
    // scene ("scene:<scene id>"), a device's on/off ("device:<plugin>:on") and the transport
    // ("transport:play", ":stop", ":record", ":loop", ":metronome", ":stopClips"). As in the
    // reference, a controller sets a switch (an activator, solo, arm, device switch, Record, Loop or
    // Metronome) on at 64 and above and off below, and presses any other button as its value rises
    // above 63; a clip slot is released as it falls to 63 or below. A note or key presses: it
    // toggles a switch, presses a clip slot's launch button (following the clip's Launch Mode) and
    // launches or plays as a click would.
    static bool isButtonTarget (const juce::String& target);
    // Whether a target exists to be mapped: a control with a range, or a button.
    bool isMappableTarget (const juce::String& target) const;
    // Key Map Mode, after the reference: a computer key (a printable character other than a space,
    // without case) drives one target, and a target has one key. A key presses its button. On a
    // control it toggles a switch, steps a choice to the next (wrapping from the mapping's maximum
    // to its minimum), and sends anything else to its minimum from at or above the midpoint of the
    // mapping's range, in fader or knob position, or to its maximum below it. While a key learn target is set, the next
    // key maps to it (one undo step); an empty target ends learning.
    juce::Result setKeyLearnTarget (const juce::String& target);
    juce::Result removeKeyMapping (const juce::String& target);
    // A key press: maps it while learning, or presses its target. used says whether the key was
    // taken (learning, or a mapped key); other keys are left for the computer keyboard and shortcuts.
    juce::Result handleMappedKey (juce::juce_wchar key, bool& used);
    // A mapped key's release: releases a clip slot it pressed, for Gate and Repeat clips.
    juce::Result releaseMappedKey (juce::juce_wchar key);
    // Knob-position mapping of a native control, used by automation editors; integer controls round.
    static float deviceAutomationValueToProportion (EffectKind, int parameter, float value);
    static float deviceAutomationProportionToValue (EffectKind, int parameter, float proportion);
    juce::Result setTrackMute (int trackIndex, bool);
    juce::Result setTrackSolo (int trackIndex, bool);
    juce::StringArray inputNames (bool midi = false) const;
    // Input configuration, after the reference's Input Config: each pair of the audio device's
    // input channels is one stereo input or two mono ones, and each input can be switched off.
    // Inputs are named by their channels; a track keeps an input that still exists. Kept with the
    // device settings.
    struct AudioInputGroup { juce::String name; int firstChannel = 0, channels = 2; bool enabled = true; bool operator== (const AudioInputGroup&) const = default; };
    std::vector<AudioInputGroup> audioInputGroups() const;
    juce::Result setAudioInputPairStereo (int firstChannel, bool stereo);
    juce::Result setAudioInputEnabled (const juce::String& inputName, bool);
    // Output configuration, after the reference's Output Config: each pair of the audio device's
    // output channels is one stereo output or two mono ones, and each can be switched off. Kept with
    // the device settings. Tracks play to an output with Audio To Ext. Out (OutputKind::external).
    struct AudioOutputGroup { juce::String name; int firstChannel = 0, channels = 2; bool enabled = true; bool operator== (const AudioOutputGroup&) const = default; };
    std::vector<AudioOutputGroup> audioOutputGroups() const;
    juce::Result setAudioOutputPairStereo (int firstChannel, bool stereo);
    juce::Result setAudioOutputEnabled (const juce::String& outputName, bool);
    juce::StringArray outputNames() const; // The outputs switched on.
    // Master Out, kept with the project: the output the master, and so every track playing to
    // Master, goes to. Tracks cannot play to it with Ext. Out, since that is the master's.
    juce::String masterOutput() const;
    juce::Result setMasterOutput (const juce::String& outputName);
    // An MPE controller's input, after the reference's per-input MPE switch: its notes record with
    // their own pitch bend, slide and pressure, a lower zone of 15 member channels. Kept with the
    // device settings.
    juce::Result setMidiInputMpe (const juce::String& inputName, bool);
    bool isMidiInputMpe (const juce::String& inputName) const;
    // The computer MIDI keyboard, after the reference: a MIDI input named Computer Keyboard, which
    // tracks choose like any input and which All MIDI Ins includes. While it is on, the UI plays it
    // from the keys (see ComputerKeyboard.h). Turning it off ends its held notes. The input is made
    // when the Session starts with audio devices, and otherwise (in tests) when first turned on.
    static constexpr const char* computerKeyboardName = "Computer Keyboard";
    juce::Result setComputerKeyboardEnabled (bool);
    bool isComputerKeyboardEnabled() const;
    // A note from the computer keyboard on channel 1, velocity 0-1; refused while it is off. A
    // repeated note-on or a note-off for a note not held does nothing.
    juce::Result computerKeyboardNote (int note, float velocity, bool on);
    // An audio track's input can be Resampling, as the reference's (its manual, section 17.4): the main output, as it
    // plays. The track records it like an input; while it records or monitors it, its own output is suppressed, so it
    // is not in what it records and does not feed back. inputNames lists the audio interface's inputs without it.
    static constexpr const char* resamplingInputName = "Resampling";
    juce::Result setTrackInput (int trackIndex, const juce::String& inputName);
    // A MIDI track's MIDI From channel, as the reference's: 0 (All Channels) takes every channel from
    // its input, 1 to 16 only that one, for monitoring, playing, recording and Capture MIDI. One undo
    // step, kept with the project; refused while recording.
    juce::Result setTrackInputChannel (int trackIndex, int channel);
    juce::Result setTrackArmed (int trackIndex, bool);
    // Audio inputs need the system's permission: macOS asks once and keeps the answer in System
    // Settings. Without it a hardware input records silence, so arming, monitoring or recording
    // one is refused with what to do, and an undetermined permission is asked for then, without
    // waiting. Sessions without audio devices are always granted it.
    enum class InputPermission { granted, undetermined, denied };
    InputPermission inputPermission() const;
    // Stands in for the system's permission and its prompt (whose answer arrives later), for tests.
    void setInputPermissionSource (std::function<InputPermission()> status, std::function<void (std::function<void (bool)>)> request);
    // Auto-Arm, after the reference: with Exclusive Arm on and no track armed by hand, the selected
    // MIDI track is armed, and given All MIDI Ins with Auto monitoring when it has no input and no
    // other track has All MIDI Ins. Selecting another track (an empty id for none) releases it,
    // taking back an input it gave. Arming, disarming or choosing an input by hand ends it. It is
    // not an undo step, is not saved, and does not change while recording or exporting.
    juce::Result autoArmTrack (const juce::String& trackId);
    juce::String autoArmedTrack() const;
    juce::Result setTrackMonitor (int trackIndex, MonitorMode);
    // Play and Record start from the insert marker when stopped; Stop leaves the play position
    // where it stopped. Continue plays on from there. Return to Start puts the insert marker at the
    // beginning. Locating (seek) moves the play position and the insert marker together; placing the
    // insert marker moves the play position too only while stopped.
    juce::Result play();
    juce::Result continuePlayback();
    // Playback's Play Arrangement Selection, as the reference's: plays from a range's start and stops
    // at its end, watched from the message thread every 2 ms. Stopping or playing again ends the watch.
    juce::Result playRange (double startSeconds, double endSeconds);
    void stop();
    // The Stop command as the user gives it, as the reference's (static reading): it stops, or while stopped
    // returns the insert marker to the start, which Playback's Return Play Position also does; true when it
    // returned. Three within 3.5 seconds of each other also send every track sustain off and All Notes Off,
    // releasing stuck notes.
    bool stopPressed();
    // Record from a stop starts playback too, unless Start Playback with Record is off: then it
    // waits until Play or a Session launch starts the transport (Continue records from where it is).
    juce::Result record();
    // The Arrangement Record button, as the reference's: pressed while recording, the recording ends
    // and playback carries on; pressed while waiting, it stops waiting; otherwise it records, Shift
    // reversing Start Playback with Record.
    juce::Result recordButton (bool shift = false);
    // Ends the Arrangement recording, keeping its takes as Stop does, while playback carries on.
    juce::Result stopRecording();
    void seek (double seconds);
    // The Arrangement's scrub area, as the reference's (its manual, sections 6.1 and 6.3): playback starts from
    // the time rounded down to the global launch quantization's grid, which becomes the insert marker; while
    // playing, it jumps there once the play head reaches the grid's next line, keeping time (at once without
    // quantization, or while recording, which the jump ends as seek does). While the scrub is held, the grid step
    // from there loops; scrubbing again before the jump moves it, and endScrub lets playback run on. The jumps
    // are made from the message thread, watched every millisecond, so they land within a device block.
    juce::Result scrub (double seconds);
    void endScrub();
    void setInsertMarker (double seconds);
    void returnToStart();
    void setTempo (double bpm); // Constant tempo only; ignored while the tempo is automated.
    // Nudge Down and Up, as the reference's momentary buttons: while one is held alone during playback,
    // playback's tempo ramps from the song tempo by up to 70% of it over six seconds, changing on 16th
    // notes, and the song keeps the beats it gained or lost. The song tempo and the project do not
    // change, and nothing happens while stopped or following external sync. Saving, rendering,
    // undo and tempo edits let the nudge go first.
    void setNudge (bool up, bool held);
    // Replaces the tempo map in one undo step: the first point at beat 0, beats increasing, 20-999 BPM.
    // Clips, automation and the loop keep their beats. One point restores a constant tempo.
    juce::Result setTempoMap (const std::vector<TempoPoint>&);
    // Conversions through the tempo map.
    double beatsAt (double seconds) const;
    double secondsAt (double beats) const;
    // The meter at the playhead, as the reference's Control Bar fields change it: numerator 1-99 over
    // 1, 2, 4, 8 or 16. Tempo stays in quarter notes per minute.
    juce::Result setTimeSignature (int numerator, int denominator);
    // Time signature markers, as the reference's. Inserting one at a beat after the start gives it a
    // meter, or changes the meter of one already there. A marker's meter can change and every marker
    // but the first, which stays at beat 0, can move or go. Each is one undo step. Indices are into
    // Snapshot::timeSignatures.
    static constexpr int maximumTimeSignatures = 4096;
    juce::Result insertTimeSignatureChange (double beat, TimeSignature);
    juce::Result setTimeSignatureChange (int index, TimeSignature);
    juce::Result moveTimeSignatureChange (int index, double beat);
    juce::Result removeTimeSignatureChange (int index);
    // A marker inside a bar leaves that bar short, a fragmentary bar. As the reference's commands:
    // Delete Fragmentary Bar Time deletes its time, and Complete Fragmentary Bar inserts the time it
    // lacks at its start, across the whole Arrangement, so the marker falls on the next bar line.
    // Insert and Delete Time move the markers after them, as everything else.
    juce::Result deleteFragmentaryBarTime (int markerIndex);
    juce::Result completeFragmentaryBar (int markerIndex);
    static constexpr int narrowestGrid = 8; // Pixels between the closest lines an adaptive grid draws.
    // The Arrangement's grid.
    EditGrid editGrid() const;
    juce::Result setEditGrid (const EditGrid&);
    // A clip's own grid, for its editor, as the reference gives every clip one: saved with the clip
    // and carried by its copies, outside the undo history.
    EditGrid clipGrid (const juce::String& clipId) const;
    juce::Result setClipGrid (const juce::String& clipId, const EditGrid&);
    // The ladder, coarsest first, and a value's length in quarter-note beats under a meter.
    static std::vector<GridValue> gridLadder();
    static double gridValueBeats (GridValue, int tuplet, TimeSignature);
    // The grid's value at a zoom, in pixels per quarter note, for a view so many beats wide.
    static GridValue gridValue (const EditGrid&, double pixelsPerBeat, double visibleBeats, TimeSignature);
    static double gridStepBeats (const EditGrid& g, double pixelsPerBeat, double visibleBeats, TimeSignature meter)
    { return gridValueBeats (gridValue (g, pixelsPerBeat, visibleBeats, meter), g.tuplet, meter); }
    // A value's name, as the Arrangement's readout shows it: "1/16", "1/8T", "5 : 1/8" for a 1/16
    // quintuplet, and bars as "1/1", "2/1".
    static juce::String gridValueName (GridValue, int tuplet);
    juce::Result tapTempo (double monotonicSeconds); // Message-thread tap time, not project time.
    // When a bar of taps (its beats in crotchets: four in 4/4, three in 6/8) has scheduled playback,
    // the tap clock's time it starts at, a tapped beat after the last tap; it starts from the insert
    // marker as Play does. Stop cancels it, and another tap before then starts it at that tap.
    std::optional<double> tappedStart() const;
    juce::Result setMetronome (const MetronomeSettings&);
    juce::Result setRecordQuantisation (RecordQuantisation);
    // The Arrangement loop: its switch and brace. Saved with the project; as in the reference, not an
    // undo step.
    void setLoop (bool enabled, double startSeconds, double endSeconds);
    juce::Result addLocator (double seconds, const juce::String& name, juce::String& createdId);
    juce::Result updateLocator (const juce::String& id, const juce::String& name, double seconds);
    juce::Result removeLocator (const juce::String& id);
    juce::Result seekLocator (const juce::String& id);
    juce::Result navigateLocator (bool forward);
    void beginEditGesture (const juce::String& name);
    void endEditGesture();
    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;
    // The names of the steps Undo and Redo would take back or do again, empty for an unnamed step or
    // none, as the reference's Edit menu names them.
    juce::String undoDescription() const;
    juce::String redoDescription() const;
    // The history, as the reference's Undo History lists it: the steps Undo would take back, the
    // latest first, and those Redo would do again, the next first. Empty while they cannot run.
    juce::StringArray undoSteps() const;
    juce::StringArray redoSteps() const;
    juce::Result exportAudio (const juce::File&, const AudioExportSettings&);
    juce::Result exportAudio (const juce::File&, ExportFormat, double sampleRate = 48000, int bitDepth = 24, double tailSeconds = 0);
    juce::Result exportWav (const juce::File&, double sampleRate = 48000, int bitDepth = 24, double tailSeconds = 0);
    // Renders every track, group and return on its own (tracks and groups without return effects,
    // returns with their sends) and the Master mix into "<project> <name>" files in a folder.
    // Existing files are only replaced with overwrite; nothing changes in the project or its history.
    juce::Result exportStems (const juce::File& folder, const AudioExportSettings&, juce::StringArray& writtenFiles, bool overwrite = false);
    // Export pumps native events; edits reject while it owns the render graph.
    bool isExporting() const;
    void cancelExport();

    juce::AudioDeviceManager& audioDeviceManager();
    // When the audio device in use disappears (an unplugged interface), playback stops instead of
    // moving to the device the system falls back to, and that device is reopened when it returns.
    // Each such change leaves a notice for the user, returned once.
    juce::String takeDeviceNotice();
    // The file type and bit depth audio takes are written in, for every input. The inputs keep it
    // in the engine's settings, so it lasts between launches.
    enum class RecordingFileType { wav, aiff, flac };
    struct RecordingFormat
    {
        RecordingFileType type = RecordingFileType::wav;
        int bitDepth = 24;
        bool operator== (const RecordingFormat&) const = default;
    };
    RecordingFormat recordingFormat() const;
    juce::Result setRecordingFormat (const RecordingFormat&);
    // Audio Engine Off stops the transport, keeping any takes, and closes the audio device; On
    // reopens the last device. While it is off nothing plays, records or launches.
    juce::Result setAudioEngineEnabled (bool);
    bool isAudioEngineEnabled() const;
    // Negotiated Hz, or the last known rate when no device is open. Read on the message thread.
    double audioSampleRateForDisplay() const;
    juce::KnownPluginList& knownPlugins();
    juce::AudioPluginFormatManager& pluginFormats();
    juce::File pluginScanDeadMansFile() const;
    // Scans the plug-in sources the preferences enable, in the background and through the separate
    // scanner process where the engine has one, as the reference's Rescan does: new and changed
    // plug-ins are added, and those removed or outside the sources dropped. everything first forgets
    // the list, as the reference's Alt/Option-click on Rescan does. Refused while a scan runs.
    juce::Result rescanPlugins (bool everything = false);
    struct PluginScanStatus { bool scanning = false; float progress = 0; juce::String plugin; };
    PluginScanStatus pluginScanStatus() const;
    void cancelPluginScan();
    juce::Result addNativeEffect (int trackIndex, EffectKind);
    // A Tuner's latest pitch: the note (MIDI numbering, 69 is A4) nearest the detected frequency at the
    // device's reference pitch, and the distance from it in cents. Nothing for silence, aperiodic input,
    // or an id that is not a Tuner that has processed audio.
    struct TunerReading { double frequency = 0; int note = 69; double cents = 0; };
    std::optional<TunerReading> tunerReading (const juce::String& pluginId) const;
    // A Spectrum device's latest block, at its Block size and Channel: dBFS magnitudes of bins 0 to
    // block/2, binHz apart. Nothing for an id that is not a Spectrum that has processed audio.
    struct SpectrumReading { double binHz = 0; std::vector<float> decibels; };
    std::optional<SpectrumReading> spectrum (const juce::String& pluginId) const;
    // MIDI Monitor: up to the last 512 messages the device received, oldest first, timed in seconds
    // on its own clock; how many it has received in all; the notes held now in channel and pitch
    // order; and the chord they spell. Nothing for an unknown id or another kind of device.
    struct MidiMonitorMessage { double seconds = 0; int status = 0, data1 = 0, data2 = 0; };
    struct HeldNote { int channel = 0, pitch = 0, velocity = 0; };
    struct MidiMonitorReading { std::vector<MidiMonitorMessage> messages; uint64_t total = 0; std::vector<HeldNote> held; juce::String chord; };
    std::optional<MidiMonitorReading> midiMonitor (const juce::String& pluginId) const;
    // The notes held now on the MIDI inputs an armed or In-monitored MIDI track takes, in pitch
    // order, as step recording uses them.
    std::vector<HeldNote> heldInputNotes (const juce::String& trackId);
    // The MIDI editor's Preview switch, as the reference's: off at first, for every MIDI track in
    // the project, saved with it without being an undo step or an unsaved change.
    bool notePreview() const;
    void setNotePreview (bool on);
    // Starts or ends a note on a MIDI track's instrument (or MIDI To port) now, whether or not the
    // transport runs, as the editor's Preview plays notes. stopNotePreviews ends every one started.
    juce::Result previewNote (const juce::String& trackId, int pitch, float velocity, bool on);
    void stopNotePreviews();
    // Device presets: a native device's or Utility's settings, a plug-in's identity and state, or a
    // rack whole, in a .halftrackpreset file. A plain device's sample choices are not included; a rack
    // keeps its devices' samples by their paths. Saving refuses to replace a file unless asked to.
    static constexpr const char* presetExtension = ".halftrackpreset";
    struct DevicePreset
    {
        juce::String name;
        bool utility = false, plugin = false, rack = false;
        EffectSettings effect;     // For native devices; a rack's kind.
        UtilitySettings settings;  // For the Utility.
        juce::PluginDescription description; // For plug-ins, with the state they save.
        juce::MemoryBlock state;
        // For racks: the rack device's tree, with its chains, devices, macro mappings and settings but
        // no automation, validated as a project's racks are.
        juce::ValueTree rackState;
    };
    static juce::Result readDevicePreset (const juce::File&, DevicePreset&);
    juce::Result saveDevicePreset (const juce::String& pluginId, const juce::File&, const juce::String& name, bool overwrite = false);
    // Adds the preset's device to a track (an instrument preset replaces the instrument) in one undo step.
    juce::Result loadDevicePreset (int trackIndex, const juce::File&, juce::String& pluginId);
    // Hot-Swap, as the reference's: a chain's device (a track's instrument included) replaced in its
    // place, in one undo step, by a preset, a native device's defaults, the Utility or a plug-in of the
    // same type: instrument, audio effect or MIDI effect. A preset of the device's own kind loads into
    // it, keeping it. `resultId` is the device then in its place.
    struct HotSwapSource
    {
        juce::File preset;                            // A device preset, or
        std::optional<EffectKind> kind;               // a native device's defaults, or
        bool utility = false;                         // the Utility, or
        std::optional<juce::PluginDescription> plugin; // a plug-in.
    };
    juce::Result hotSwapDevice (const juce::String& chainId, const juce::String& pluginId, const HotSwapSource&, juce::String& resultId);
    // A hosted plug-in's description, by its device id.
    std::optional<juce::PluginDescription> pluginDescription (const juce::String& pluginId) const;
    // Devices inside racks share these commands and setDeviceAutomation with track devices.
    juce::Result setNativeEffectSettings (const juce::String& pluginId, const EffectSettings&);
    // Device A/B comparison, as the reference's (its manual, section 23.2.2): a built-in device keeps two
    // states of its controls, A and B, B starting as a copy of A. Switching shows the other state, its
    // values taking the controls' places as a change by hand would (an automated control's lane is
    // overridden until Re-Enable Automation); copying gives the shown state's values to the other. Each
    // is one undo step. Presets and saved projects carry the shown state's values as the controls'.
    juce::Result switchDeviceCompareState (const juce::String& deviceId);
    juce::Result copyDeviceCompareState (const juce::String& deviceId);
    // Racks: each command is one undo step and validates everything before changing the project.
    juce::Result addRackChain (const juce::String& rackId, const juce::String& name, juce::String& chainId, int index = -1);
    juce::Result removeRackChain (const juce::String& chainId);
    juce::Result moveRackChain (const juce::String& chainId, int destinationIndex);
    juce::Result duplicateRackChain (const juce::String& chainId, juce::String& duplicateId);
    juce::Result setRackChainSettings (const juce::String& chainId, const RackChainSettings&);
    // Chains keep MIDI effects, then one instrument, then audio effects; an instrument replaces the chain's instrument.
    juce::Result addRackDevice (const juce::String& chainId, EffectKind, juce::String& deviceId, int index = -1);
    // Adds a channel Utility among a chain's audio devices.
    juce::Result addRackUtility (const juce::String& chainId, juce::String& deviceId, int index = -1);
    juce::Result removeRackDevice (const juce::String& deviceId);
    juce::Result moveRackDevice (const juce::String& deviceId, int destinationIndex);
    juce::Result setRackDeviceEnabled (const juce::String& deviceId, bool);
    // Opens a device's own window, for devices on tracks or inside racks.
    juce::Result showDeviceEditor (const juce::String& deviceId);
    // Loads an audio file into a Sampler inside a rack.
    juce::Result setRackDeviceSample (const juce::String& deviceId, const juce::File&);
    // Adds the mapping, replacing any mapping of the same target control. The first mapping of a
    // macro moves the macro to the control's current position.
    juce::Result setRackMacroMapping (const juce::String& rackId, const MacroMapping&);
    juce::Result removeRackMacroMapping (const juce::String& rackId, int macro, const juce::String& targetId, int parameter);
    juce::Result setRackVisibleMacros (const juce::String& rackId, int count);
    // Names a macro (1-64 characters); an empty name returns it to its automatic name.
    juce::Result setRackMacroName (const juce::String& rackId, int macro, const juce::String& name);
    // Macro variations, as the reference's (its manual, section 25.7.3): New stores the macros as
    // "Variation N", numbered in sequence (`index` is where it went); launching one gives each macro
    // not excluded from variations its value; overwriting stores the macros in it; renaming (one line
    // of 1-64 characters), duplicating (after it, with its name) and deleting edit the list. Each is
    // one undo step. A rack holds at most 128.
    juce::Result addRackVariation (const juce::String& rackId, int& index);
    juce::Result launchRackVariation (const juce::String& rackId, int index);
    juce::Result overwriteRackVariation (const juce::String& rackId, int index);
    juce::Result renameRackVariation (const juce::String& rackId, int index, const juce::String& name);
    juce::Result duplicateRackVariation (const juce::String& rackId, int index, int& copyIndex);
    juce::Result removeRackVariation (const juce::String& rackId, int index);
    // Rand, as the reference's (section 25.7.2): each mapped macro not excluded from randomization
    // takes a random whole value from 0 to 127, in one undo step.
    juce::Result randomizeRackMacros (const juce::String& rackId);
    // Excludes a macro from variations or from randomization, or includes it again. One undo step.
    juce::Result setRackMacroExcluded (const juce::String& rackId, int macro, bool fromVariations, bool excluded);
    // Drum Rack: a sample on a pad (note 0-127) goes into the pad's Sampler, or a new chain that
    // receives the note and plays it at C3 with a one-shot Sampler; an empty file removes the pad's chains.
    juce::Result setDrumRackPadSample (const juce::String& rackId, int note, const juce::File&, juce::String& chainId);
    // Swaps two pads' chains by exchanging their receive notes.
    juce::Result swapDrumRackPads (const juce::String& rackId, int note, int otherNote);
    juce::Result addRackReturn (const juce::String& rackId, const juce::String& name, juce::String& returnId);
    juce::Result removeRackReturn (const juce::String& returnId);
    // Group: wraps built-in devices of one track (by ID, all MIDI effects or all audio devices) in
    // track order into a new rack with one chain, at the first device's position. groupInstrument
    // wraps the instrument and the built-in audio devices after it into an Instrument Rack.
    juce::Result groupDevices (int trackIndex, const juce::StringArray& pluginIds, juce::String& rackId);
    juce::Result groupInstrument (const juce::String& trackId, juce::String& rackId);
    // Ungroup: puts a one-chain rack's devices back on its track in the rack's place.
    juce::Result ungroupRack (const juce::String& rackId);
    juce::Result addUtility (int trackIndex);
    juce::Result setUtilitySettings (const juce::String& pluginId, const UtilitySettings&);
    juce::Result movePlugin (int trackIndex, int pluginIndex, int destinationIndex);
    // A hosted plug-in's role, from its description rather than its file: an instrument, a MIDI
    // effect (one whose category says MIDI, as Audio Units' MIDI processors do), or an audio effect.
    enum class PluginRole { instrument, audioEffect, midiEffect };
    static PluginRole pluginRole (const juce::PluginDescription&);
    // "Instrument", "Audio Effect" or "MIDI Effect", its format, and its main channel counts when known.
    static juce::String pluginSummary (const juce::PluginDescription&);
    // Inserts a hosted audio effect after the track's instrument. An instrument plug-in instead
    // becomes a MIDI track's instrument, replacing the one it had (one undo step); a MIDI effect
    // goes on a MIDI track ahead of its instrument. Both are refused on audio tracks.
    juce::Result addPlugin (int trackIndex, const juce::PluginDescription&);
    juce::Result setPluginEnabled (int trackIndex, int pluginIndex, bool);
    juce::Result removePlugin (int trackIndex, int pluginIndex);
    // Device chains, as the reference's tracks each have one: a track's (by its id), a group's (by
    // its id) or the Main's (mainChain). A group's or the Main's takes audio effects only, before its
    // mixer: native audio effects, the Utility and effect plug-ins. These take a chain's id; on a
    // track's chain they act as the track-index commands do.
    static constexpr const char* mainChain = "main";
    juce::Result addNativeEffect (const juce::String& chainId, EffectKind);
    juce::Result addUtility (const juce::String& chainId);
    juce::Result addPlugin (const juce::String& chainId, const juce::PluginDescription&);
    juce::Result movePlugin (const juce::String& chainId, int pluginIndex, int destinationIndex);
    juce::Result setPluginEnabled (const juce::String& chainId, int pluginIndex, bool);
    // Switches the devices from first to last in a chain on or off together, one undo step, as the reference's
    // activator does for a selection of several devices.
    juce::Result setPluginsEnabled (const juce::String& chainId, int firstIndex, int lastIndex, bool);
    juce::Result removePlugin (const juce::String& chainId, int pluginIndex);
    juce::Result showPluginEditor (const juce::String& chainId, int pluginIndex);
    juce::Result setPluginParameter (int trackIndex, int pluginIndex, int parameterIndex, float normalisedValue);
    juce::Result showPluginEditor (int trackIndex, int pluginIndex);
    void closePluginEditors();
    // The open plug-in windows hide and show together, as the reference's View > Plug-In Windows
    // does. Opening an editor shows them all again.
    bool pluginEditorsShown() const;
    void setPluginEditorsShown (bool);

private:
    juce::Result startProject (bool builtInDefaultSet);
    juce::Result writeProject (const juce::File&, bool copy);
    struct Impl;
    std::unique_ptr<Impl> impl;
    juce::Result beginRecording (bool waitForPlay);
    void finishRecording (bool stopTransport);
    void recordIfWaiting(); // A launch or Continue started the transport: a waiting Record starts.
    // Inserts time signature markers copied with pasted time, and the meter that goes on after it.
    juce::Result pasteMeters (double atBeat, double lengthBeats, const std::vector<TimeSignatureChange>& copied, TimeSignature after);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
};

int runSessionTests (const juce::File& artifactDirectory);
int runMidiTests (const juce::File& artifactDirectory);
}
