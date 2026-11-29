#include "Session.h"
#include <algorithm>
#include <set>
#include <cmath>
#include <iostream>
#include <stdexcept>

// Take lanes and comping, through the synthetic device. Each recorded pass on an armed track is
// kept in a take lane as well as the main lane, a new lane when the last one has material at or
// after the pass's start. Comping copies a lane's range into the main lane, replacing what was
// there, and cycling swaps in the next or previous lane. Lanes are edited with undo, and reopen
// with their audio collected.
namespace halftrack
{
std::unique_ptr<juce::AudioIODeviceType> makeSyntheticTestDeviceType();
float pumpSyntheticTestDevice (Session&, int blocks);
juce::AudioBuffer<float> captureSyntheticTestDevice (Session&, int blocks);
namespace
{
void check (bool v, const juce::String& text)
{ if (! v) throw std::runtime_error (text.toStdString()); std::cout << "PASS take lanes: " << text << std::endl; }
void ok (const juce::Result& r, const juce::String& text) { check (r.wasOk(), text + (r.failed() ? ": " + r.getErrorMessage() : "")); }
constexpr int blocksPerSecond = 48000 / 256;
bool near (double a, double b) { return std::abs (a - b) < 1e-3; }
void take (Session& s, double from, double seconds)
{
    s.seek (from); ok (s.record(), "record");
    pumpSyntheticTestDevice (s, (int) std::lround (seconds * blocksPerSecond));
    s.stop();
}
std::vector<Session::ClipInfo> sorted (std::vector<Session::ClipInfo> clips)
{ std::sort (clips.begin(), clips.end(), [] (const auto& a, const auto& b) { return a.start < b.start; }); return clips; }
}

int runTakeLanesTests (const juce::File& artifacts)
{
    try
    {
        const auto root = artifacts.getChildFile ("take-lanes-" + juce::Uuid().toString()); ok (root.createDirectory(), "create fixtures");
        Session s (false, makeSyntheticTestDeviceType());
        const auto project = root.getChildFile ("Takes").getChildFile ("Takes.halftrack");
        ok (s.saveProject (project), "save a recording destination");
        ok (s.setTrackInput (0, s.inputNames()[0]), "route the input"); ok (s.setTrackArmed (0, true), "arm the track");
        pumpSyntheticTestDevice (s, 8);
        const auto track = [&] { return s.snapshot().tracks[0]; };
        const auto trackId = track().id;
        check (track().takeLanes.empty(), "a new track has no take lanes");

        take (s, 0, 1);
        auto lanes = track().takeLanes;
        check (track().clips.size() == 1 && lanes.size() == 1 && lanes[0].name == "Take 1" && lanes[0].clips.size() == 1
               && lanes[0].clips[0].file == track().clips[0].file && near (lanes[0].clips[0].start, track().clips[0].start) && near (lanes[0].clips[0].length, track().clips[0].length)
               && lanes[0].clips[0].id != track().clips[0].id, "a recorded pass plays in the main lane and is kept in Take 1");
        const auto first = lanes[0].clips[0];
        s.undo();
        check (track().clips.empty() && track().takeLanes.empty(), "one undo removes the take from both lanes");
        s.redo();

        take (s, 0, 1);
        lanes = track().takeLanes;
        check (lanes.size() == 2 && lanes[1].name == "Take 2" && lanes[1].clips.size() == 1 && lanes[1].clips[0].file != first.file,
               "a pass over Take 1's material gets a lane of its own");
        const auto second = lanes[1].clips[0];
        take (s, 2, .5);
        lanes = track().takeLanes;
        check (lanes.size() == 2 && lanes[0].clips.size() == 2 && near (sorted (lanes[0].clips)[1].start, 2),
               "a pass after a lane's material reuses that lane");

        // Comping: the main lane holds Take 2 over the first second; comp Take 1 into 0.25-0.5 s.
        const auto laneOne = lanes[0].id, laneTwo = lanes[1].id;
        {
            // The pass in the main lane came from Take 2, so cycling back from it reaches Take 1.
            const auto at = [&] (double seconds) { for (const auto& c : track().clips) if (c.start <= seconds + 1e-9 && c.start + c.length > seconds) return c.file; return juce::File(); };
            ok (s.cycleTake (trackId, .25, .5, false), "cycle back from the pass just recorded");
            check (at (.3) == first.file, "it reaches Take 1, not the Take 2 already playing");
            s.undo();
            check (at (.3) == second.file, "one undo plays Take 2 again");
        }
        check (s.compTake (laneOne, .5, .25).failed() && s.compTake ("missing", 0, 1).failed(), "comping needs a lane and a forward range");
        ok (s.compTake (laneOne, .25, .5), "comp Take 1 from 0.25 to 0.5 s");
        auto main = sorted (track().clips);
        const auto inRange = [&] (const std::vector<Session::ClipInfo>& clips, double at)
        { for (const auto& c : clips) if (c.start <= at + 1e-9 && c.start + c.length > at) return c; return Session::ClipInfo {}; };
        check (inRange (main, .3).file == first.file && near (inRange (main, .3).start, .25) && near (inRange (main, .3).length, .25)
               && near (inRange (main, .3).sourceOffset - first.sourceOffset, .25 - first.start), "the main lane plays Take 1 in the range, at its own timing");
        check (inRange (main, .1).file == second.file && inRange (main, .7).file == second.file, "and Take 2 around it");
        s.undo();
        check (inRange (sorted (track().clips), .3).file == second.file, "one undo restores the main lane");
        s.redo();
        const auto beforeEdgeCycle = track().clips.size();
        ok (s.cycleTake (trackId, std::nextafter (.25, 0.0), std::nextafter (.5, 1.0), true),
            "cycle a mouse range whose endpoints straddle the existing comp by one floating-point step");
        check (inRange (sorted (track().clips), .3).file == second.file && track().clips.size() == beforeEdgeCycle,
               "an adjoining take cannot win a sub-sample boundary overlap or make a tiny clip");
        s.undo();
        ok (s.cycleTake (trackId, .25, .5, true), "cycle to the next take");
        check (inRange (sorted (track().clips), .3).file == second.file, "the range now plays Take 2");
        ok (s.cycleTake (trackId, .25, .5, true), "and again");
        check (inRange (sorted (track().clips), .3).file == first.file, "wrapping back to Take 1");
        check (s.cycleTake (trackId, 10, 11, true).failed(), "a range no lane covers cannot cycle");

        // Auditioning: Take 2 plays in place of the main lane, which the snapshot keeps showing.
        const auto hear = [&] { s.seek (.25); ok (s.play(), "play"); auto out = captureSyntheticTestDevice (s, 30); s.stop(); return out; };
        const auto difference = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
        {
            // The first block follows the transport starting, so comparison begins at the second.
            float worst = 0;
            for (int c = 0; c < 2; ++c) for (int n = 256; n < std::min (a.getNumSamples(), b.getNumSamples()); ++n) worst = std::max (worst, std::abs (a.getSample (c, n) - b.getSample (c, n)));
            return worst;
        };
        ok (s.setTrackArmed (0, false), "disarm, so only the clips play"); pumpSyntheticTestDevice (s, 8);
        const auto mainHeard = hear();
        check (mainHeard.getMagnitude (0, mainHeard.getNumSamples()) > .01f && difference (mainHeard, hear()) < 1e-6f, "the main lane plays the same way twice");
        const auto shown = track().clips;
        ok (s.auditionTakeLane (laneTwo), "audition Take 2");
        check (track().auditionLane == laneTwo && track().clips.size() == shown.size() && track().clips[0].id == shown[0].id,
               "the auditioned track still shows its main lane");
        check (difference (mainHeard, hear()) > .01f, "auditioning plays Take 2 where the main lane plays Take 1");
        s.stopAuditioning();
        check (track().auditionLane.isEmpty() && difference (mainHeard, hear()) < 1e-6f, "stopping the audition brings the main lane back exactly");
        ok (s.auditionTakeLane (laneOne), "audition Take 1");
        ok (s.setTrackPan (0, .25f), "an edit while auditioning");
        check (track().auditionLane.isEmpty() && track().pan == .25f && track().clips.size() == shown.size(), "the edit ends the audition and applies to the main lane");
        s.undo();
        check (track().pan == 0 && difference (mainHeard, hear()) < 1e-6f, "undo then leaves the main lane as it was");

        // Managing lanes.
        juce::String added;
        ok (s.insertTakeLane (trackId, added), "insert a take lane");
        check (track().takeLanes.size() == 3 && track().takeLanes[2].clips.empty() && track().takeLanes[2].name == "Take 3", "it is empty and named for its place");
        ok (s.renameTakeLane (added, "Keeper"), "rename it");
        check (track().takeLanes[2].name == "Keeper" && s.renameTakeLane (added, "  ").failed(), "names must not be blank");
        ok (s.removeTakeLane (added), "delete it");
        check (track().takeLanes.size() == 2, "it is gone");
        s.undo(); check (track().takeLanes.size() == 3 && track().takeLanes[2].name == "Keeper", "undo returns it with its name");
        s.undo(); s.undo(); check (track().takeLanes.size() == 2, "and undoes the insert");
        juce::String copy;
        ok (s.duplicateTakeLane (track().takeLanes[0].id, copy), "duplicate Take 1");
        check (track().takeLanes.size() == 3 && track().takeLanes[1].id == copy && track().takeLanes[1].name == track().takeLanes[0].name
                   && track().takeLanes[1].clips.size() == track().takeLanes[0].clips.size() && track().takeLanes[1].clips[0].id != track().takeLanes[0].clips[0].id
                   && track().takeLanes[1].clips[0].file == track().takeLanes[0].clips[0].file && std::abs (track().takeLanes[1].clips[0].start - track().takeLanes[0].clips[0].start) < 1e-9,
               "the copy sits below Take 1 with its name and its takes, under fresh identities, at the same times and from the same audio");
        check (s.duplicateTakeLane ("missing", copy).failed(), "an unknown lane is refused");
        s.undo(); check (track().takeLanes.size() == 2, "one undo removes the copy");
        // Delete Unused Take Lanes: a lane is in use while the main lane plays something from it.
        check (s.unusedTakeLanes ({ trackId }).isEmpty(), "both takes are in use: Take 2's pass plays in the main lane, with Take 1's comp and later pass");
        ok (s.insertTakeLane (trackId, added), "insert an empty lane");
        check (s.unusedTakeLanes ({ trackId }) == juce::StringArray { added } && s.unusedTakeLanes ({ "missing" }).isEmpty(), "which is unused; an unknown track has none");
        ok (s.removeTakeLanes (s.unusedTakeLanes ({ trackId })), "delete the unused lanes");
        check (track().takeLanes.size() == 2, "only it goes");
        s.undo(); check (track().takeLanes.size() == 3, "one undo brings it back");
        s.undo(); check (track().takeLanes.size() == 2, "and another undoes the insert");
        // Reordering and resizing, as the reference's (its manual, section 21.2).
        const auto firstLane = track().takeLanes[0].id, secondLane = track().takeLanes[1].id;
        ok (s.moveTakeLane (secondLane, 0), "move Take 2 above Take 1");
        check (track().takeLanes[0].id == secondLane && track().takeLanes[1].id == firstLane && s.undoSteps()[0] == "Move take lane", "it goes first, one undo step");
        check (s.moveTakeLane ("missing", 0).failed(), "an unknown lane is refused");
        s.undo(); check (track().takeLanes[0].id == firstLane && track().takeLanes[1].id == secondLane, "undo puts it back");
        const auto history = s.undoSteps();
        ok (s.setTakeLaneHeight (secondLane, 80), "make Take 2 80 pixels high");
        check (track().takeLanes[1].height == 80 && track().takeLanes[0].height == 0 && s.undoSteps() == history && s.setTakeLaneHeight (secondLane, 10).failed(),
               "it is, outside the undo history as a track's height is; less than a track's least is refused");
        // A sample put into a take lane, as the reference takes samples dragged there (its manual, section 21.4).
        {
            const auto sample = root.getChildFile ("Lane Sample.wav");
            {
                juce::AudioBuffer<float> x (1, 24000);
                for (int n = 0; n < x.getNumSamples(); ++n) x.setSample (0, n, 0.25f * (float) std::sin (2 * juce::MathConstants<double>::pi * 220.0 * n / 48000.0));
                juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> stream (sample.createOutputStream());
                auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (24));
                check (writer != nullptr && writer->writeFromAudioSampleBuffer (x, 0, x.getNumSamples()), "write a half-second sample");
            }
            const auto laneClips = track().takeLanes[0].clips.size(), mainClips = track().clips.size();
            ok (s.importAudioToTakeLane (firstLane, sample, 3), "put it into Take 1 at 3 s");
            const auto lane = track().takeLanes[0];
            const auto added = std::find_if (lane.clips.begin(), lane.clips.end(), [] (const auto& c) { return near (c.start, 3); });
            check (lane.clips.size() == laneClips + 1 && added != lane.clips.end() && near (added->length, 0.5) && added->file.isAChildOf (s.projectAssets())
                       && track().clips.size() == mainClips && s.undoSteps()[0] == "Import audio to take lane",
                   "Take 1 holds it at 3 s, half a second long, from the project's media, the main lane unchanged, one undo step");
            check (s.importAudioToTakeLane ("missing", sample, 0).failed() && s.importAudioToTakeLane (firstLane, root.getChildFile ("none.wav"), 0).failed(),
                   "an unknown lane and a missing file are refused");
            s.undo();
            check (track().takeLanes[0].clips.size() == laneClips, "undo takes it out");
        }
        // A MIDI file put onto a MIDI track's take lane or main lane: its tracks together in one clip (section 21.4).
        {
            const auto midiFile = root.getChildFile ("Lane Notes.mid");
            {
                juce::MidiFile midi; midi.setTicksPerQuarterNote (960);
                for (const auto& [channel, pitch] : { std::pair { 1, 60 }, std::pair { 2, 67 } })
                {
                    juce::MidiMessageSequence part;
                    auto on = juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) 100); on.setTimeStamp (960); part.addEvent (on);
                    auto off = juce::MidiMessage::noteOff (channel, pitch, (juce::uint8) 50); off.setTimeStamp (3 * 960); part.addEvent (off);
                    part.updateMatchedPairs(); midi.addTrack (part);
                }
                std::unique_ptr<juce::OutputStream> stream (midiFile.createOutputStream());
                check (stream != nullptr && midi.writeTo (*stream, 1), "write a MIDI file of two tracks");
            }
            ok (s.addMidiTrack ("Lane MIDI"), "add a MIDI track");
            const auto midiTrack = s.snapshot().tracks.back().id;
            juce::String midiLane;
            ok (s.insertTakeLane (midiTrack, midiLane), "with a take lane");
            const auto midiTrackInfo = [&] { const auto snap = s.snapshot(); for (const auto& t : snap.tracks) if (t.id == midiTrack) return t; return Session::TrackInfo {}; };
            juce::String clipId;
            ok (s.importMidiFileToTrack ({}, midiLane, midiFile, 4, clipId), "put it into the MIDI track's take lane at beat 4");
            const auto lane = midiTrackInfo().takeLanes[0];
            std::vector<int> pitches;
            if (! lane.clips.empty()) for (const auto& n : lane.clips[0].notes) pitches.push_back (n.pitch);
            std::sort (pitches.begin(), pitches.end());
            check (lane.clips.size() == 1 && lane.clips[0].id == clipId && near (lane.clips[0].startBeat, 4) && near (lane.clips[0].lengthBeats, 3)
                       && pitches == std::vector<int> { 60, 67 } && lane.clips[0].name == "Lane Notes" && midiTrackInfo().clips.empty() && s.undoSteps()[0] == "Import MIDI file",
                   "the lane holds one clip named for the file with both its tracks' notes, at beat 4 and three beats long, the main lane unchanged, one undo step");
            s.undo();
            check (midiTrackInfo().takeLanes[0].clips.empty(), "undo takes it out");
            ok (s.importMidiFileToTrack (midiTrack, {}, midiFile, 2, clipId), "put it onto the MIDI track's main lane at beat 2");
            check (midiTrackInfo().clips.size() == 1 && midiTrackInfo().clips[0].id == clipId && near (midiTrackInfo().clips[0].startBeat, 2) && midiTrackInfo().clips[0].notes.size() == 2,
                   "the main lane holds it");
            s.undo();
            check (s.importMidiFileToTrack ({}, firstLane, midiFile, 0, clipId).failed() && s.importMidiFileToTrack ({}, "missing", midiFile, 0, clipId).failed()
                       && s.importMidiFileToTrack (midiTrack, {}, root.getChildFile ("none.mid"), 0, clipId).failed(),
                   "an audio track's lane, an unknown lane and a missing file are refused");
            const auto tracksNow = s.snapshot().tracks;
            const auto index = (int) (std::find_if (tracksNow.begin(), tracksNow.end(), [&] (const auto& t) { return t.id == midiTrack; }) - tracksNow.begin());
            ok (s.removeTrack (index), "remove the MIDI track");
        }

        // Reopening.
        ok (s.setTrackArmed (0, false), "disarm");
        ok (s.saveProject (project), "save the takes");
        const auto assets = project.getSiblingFile ("Takes Assets");
        check (track().takeLanes[0].clips[0].file.isAChildOf (assets) && track().takeLanes[1].clips[0].file.isAChildOf (assets), "the takes' audio is in the project's assets");
        const auto before = track();
        ok (s.loadProject (project), "reopen");
        const auto after = s.snapshot().tracks[0];
        check (after.takeLanes.size() == 2 && after.takeLanes[0].clips.size() == 2 && after.takeLanes[1].clips[0].file == before.takeLanes[1].clips[0].file
               && after.takeLanes[1].clips[0].file.existsAsFile() && s.missingMedia().isEmpty(), "the lanes reopen with their audio");
        check (after.takeLanes[1].height == 80, "and Take 2 its height");
        {
            auto text = project.loadFileAsString();
            const auto at = text.indexOf ("halftrackHeight=\"80\"");
            const auto broken = project.getSiblingFile ("Lane Height.halftrack");
            check (at > 0 && broken.replaceWithText (text.replaceSection (at, 20, "halftrackHeight=\"5\"")), "write a project with a lane 5 pixels high");
            const auto generation = s.snapshot().projectGeneration;
            check (s.loadProject (broken).failed() && s.snapshot().projectGeneration == generation, "it is refused, the open project kept");
        }
        // Loop recording, as the reference's: each pass round a loop becomes a take lane of its own,
        // and the last pass recorded ends up on top in the main lane. A one-second loop, shorter than
        // the engine's own minimum, records 3.5 passes of audio into one file, cut into passes.
        {
            ok (s.setTrackInput (0, s.inputNames()[0]), "route the input again"); ok (s.setTrackArmed (0, true), "and arm");
            pumpSyntheticTestDevice (s, 8);
            const auto lanesBefore = track().takeLanes.size();
            s.setLoop (true, 8, 9);
            take (s, 8, 3.5);
            const auto t = track();
            // The two lanes free after the loop's start are reused, as the reference reuses them, and two more made.
            std::vector<Session::ClipInfo> passes;
            for (const auto& lane : t.takeLanes) for (const auto& c : lane.clips) if (c.start >= 8 - 1e-6) passes.push_back (c);
            std::sort (passes.begin(), passes.end(), [] (const auto& a, const auto& b) { return a.sourceOffset < b.sourceOffset; });
            check (t.takeLanes.size() == lanesBefore + 2 && passes.size() == 4, "3.5 passes fill four take lanes, the two free after the loop's start reused");
            bool laidOut = passes.size() == 4;
            for (size_t k = 0; laidOut && k < 4; ++k)
                laidOut = near (passes[k].start, 8) && near (passes[k].sourceOffset - passes[0].sourceOffset, (double) k) && passes[k].file == passes[0].file
                       && (k < 3 ? near (passes[k].length, 1) : passes[k].length > .4 && passes[k].length < .6);
            check (laidOut, "each lane holds its pass at the loop, one second each and the last a half, in order through one file");
            std::vector<Session::ClipInfo> main;
            for (const auto& c : t.clips) if (c.start >= 8 - 1e-6 && c.start < 9) main.push_back (c);
            main = sorted (main);
            check (main.size() == 2 && near (main[0].start, 8) && near (main[0].sourceOffset, passes[3].sourceOffset) && near (main[0].length, passes[3].length)
                       && near (main[1].start, 8 + passes[3].length) && near (main[1].sourceOffset, passes[2].sourceOffset + passes[3].length) && near (main[1].start + main[1].length, 9),
                   "the main lane plays the last pass, and the third after it");
            s.undo();
            check (track().takeLanes.size() == lanesBefore && track().takeLanes[0].clips.size() == 2, "one undo removes every pass");
            s.redo();

            // Ended with the Record button instead of Stop, as the reference's ends it, the passes are
            // the same and playback carries on round the loop.
            s.seek (8); ok (s.record(), "record round the loop again");
            pumpSyntheticTestDevice (s, (int) std::lround (2.5 * blocksPerSecond));
            ok (s.recordButton(), "press Record to end it");
            check (s.snapshot().playing && s.snapshot().looping && ! s.snapshot().recording, "playback carries on round the loop");
            pumpSyntheticTestDevice (s, blocksPerSecond);
            const auto at = s.snapshot().position;
            s.stop();
            check (at >= 8 && at < 9, "still looping a second later (" + juce::String (at, 3) + " s)");
            std::vector<Session::ClipInfo> again;
            for (const auto& lane : track().takeLanes)
                for (const auto& c : lane.clips) if (c.start >= 8 - 1e-6 && c.file != passes[0].file) again.push_back (c);
            std::sort (again.begin(), again.end(), [] (const auto& a, const auto& b) { return a.sourceOffset < b.sourceOffset; });
            bool split = again.size() == 3;
            for (size_t k = 0; split && k < 3; ++k)
                split = near (again[k].start, 8) && near (again[k].sourceOffset - again[0].sourceOffset, (double) k) && again[k].file == again[0].file
                     && (k < 2 ? near (again[k].length, 1) : again[k].length > .4 && again[k].length < .6);
            check (split, "its 2.5 passes are cut into three lanes, one second each and the last a half (" + juce::String ((int) again.size()) + " passes)");

            // From before the loop, as the reference's does, recording starts where the transport is:
            // the first pass runs from there to the loop's end, then a pass each time round.
            std::set<juce::String> earlier;
            for (const auto& lane : track().takeLanes) for (const auto& c : lane.clips) earlier.insert (c.id);
            s.seek (7); ok (s.record(), "record from a second before the loop");
            pumpSyntheticTestDevice (s, (int) std::lround (2.5 * blocksPerSecond));
            s.stop();
            std::vector<Session::ClipInfo> rolled;
            for (const auto& lane : track().takeLanes)
                for (const auto& c : lane.clips) if (! earlier.count (c.id)) rolled.push_back (c);
            std::sort (rolled.begin(), rolled.end(), [] (const auto& a, const auto& b) { return a.sourceOffset < b.sourceOffset; });
            check (rolled.size() == 2 && near (rolled[0].start, 7) && near (rolled[0].length, 2) && near (rolled[1].start, 8)
                       && near (rolled[1].sourceOffset - rolled[0].sourceOffset, 2) && rolled[1].length > .4 && rolled[1].length < .6,
                   "the first pass runs from 7 s to the loop's end, and the second round the loop (" + [&] { juce::String d; for (const auto& c : rolled) d << juce::String (c.start, 3) << "+" << juce::String (c.length, 3) << "@" << juce::String (c.sourceOffset, 3) << " "; return d.trim(); }() + ")");
            ok (s.setTrackArmed (0, false), "disarm the audio track");
        }
        // MIDI loop recording through the computer keyboard: a note in each pass.
        {
            ok (s.addMidiTrack ("Keys"), "a MIDI track");
            int keys = -1;
            for (int i = 0; i < (int) s.snapshot().tracks.size(); ++i) if (s.snapshot().tracks[(size_t) i].name == "Keys") keys = i;
            ok (s.setComputerKeyboardEnabled (true), "the computer keyboard on");
            ok (s.setTrackInput (keys, Session::computerKeyboardName), "Keys takes it"); ok (s.setTrackArmed (keys, true), "arm Keys");
            pumpSyntheticTestDevice (s, 8);
            s.setLoop (true, 12, 14);
            s.seek (12); ok (s.record(), "record round a two-second loop");
            for (const int pitch : { 60, 62, 64 })
            {
                pumpSyntheticTestDevice (s, blocksPerSecond / 4);
                ok (s.computerKeyboardNote (pitch, .8f, true), "play a note");
                pumpSyntheticTestDevice (s, blocksPerSecond / 4);
                ok (s.computerKeyboardNote (pitch, 0, false), "release it");
                if (pitch != 64) pumpSyntheticTestDevice (s, blocksPerSecond * 3 / 2);
            }
            pumpSyntheticTestDevice (s, blocksPerSecond / 2);
            s.stop(); pumpSyntheticTestDevice (s, 8);
            const auto k = s.snapshot().tracks[(size_t) keys];
            bool lanes = k.takeLanes.size() == 3;
            const int pitches[] { 60, 62, 64 };
            for (size_t l = 0; lanes && l < 3; ++l)
                lanes = k.takeLanes[l].clips.size() == 1 && near (k.takeLanes[l].clips[0].start, 12) && k.takeLanes[l].clips[0].notes.size() == 1
                     && k.takeLanes[l].clips[0].notes[0].pitch == pitches[l] && std::abs (k.takeLanes[l].clips[0].notes[0].startBeat - .5) < .1;
            check (lanes, "three MIDI passes make three lanes, each holding its own note half a beat in");
            int heard = 0; bool onlyLast = true;
            for (const auto& c : k.clips) for (const auto& n : c.notes) { ++heard; onlyLast = onlyLast && n.pitch == 64; }
            check (heard == 1 && onlyLast, "the main lane plays the last pass, its note replacing the earlier ones under it");
            // With Arrangement Overdub on, as the reference's, a take adds its notes to what it records over.
            check (! s.arrangementOverdub(), "Arrangement Overdub is off at first");
            s.setArrangementOverdub (true);
            s.setLoop (false, 12, 14);
            s.seek (12); ok (s.record(), "record over the last pass with Arrangement Overdub on");
            pumpSyntheticTestDevice (s, blocksPerSecond / 4);
            ok (s.computerKeyboardNote (67, .8f, true), "play another note");
            pumpSyntheticTestDevice (s, blocksPerSecond / 4);
            ok (s.computerKeyboardNote (67, 0, false), "release it");
            pumpSyntheticTestDevice (s, blocksPerSecond);
            s.stop(); pumpSyntheticTestDevice (s, 8);
            const auto pitchesOf = [&]
            {
                const auto track = s.snapshot().tracks[(size_t) keys]; // A copy: the snapshot is a temporary.
                std::set<int> pitches;
                for (const auto& c : track.clips) for (const auto& n : c.notes) pitches.insert (n.pitch);
                return pitches;
            };
            const auto merged = pitchesOf();
            check (merged.count (64) == 1 && merged.count (67) == 1, "the main lane keeps the earlier note with the new one");
            s.undo();
            const auto before = pitchesOf();
            check (before == std::set<int> { 64 }, "one undo takes the overdub back");
            // The take's notes win over the earlier ones of their key, as recorded notes do in the reference: the
            // earlier note ends where the take's starts.
            s.seek (12); ok (s.record(), "record the last pass's key a little later with Arrangement Overdub on");
            pumpSyntheticTestDevice (s, blocksPerSecond / 4 + blocksPerSecond / 10);
            ok (s.computerKeyboardNote (64, .8f, true), "play it");
            pumpSyntheticTestDevice (s, blocksPerSecond / 4);
            ok (s.computerKeyboardNote (64, 0, false), "release it");
            pumpSyntheticTestDevice (s, blocksPerSecond);
            s.stop(); pumpSyntheticTestDevice (s, 8);
            {
                const auto track = s.snapshot().tracks[(size_t) keys];
                std::vector<Session::MidiNoteInfo> same;
                for (const auto& c : track.clips) for (const auto& n : c.notes) if (n.pitch == 64) same.push_back (n);
                std::sort (same.begin(), same.end(), [] (const auto& a, const auto& b) { return a.startBeat < b.startBeat; });
                check (same.size() == 2 && same[0].startBeat + same[0].lengthBeats <= same[1].startBeat + 1e-9 && same[0].lengthBeats < .4 && same[1].lengthBeats > .3,
                       "the earlier note of the key ends where the take's starts (" + [&] { juce::String d; for (const auto& n : same) d << n.startBeat << "+" << n.lengthBeats << " "; return d.trim(); }() + ")");
            }
            s.undo();
            s.setArrangementOverdub (false);
            {
                // With it off, a take over the main lane's clip replaces the notes it records over, and is kept in a take lane.
                const auto lanesBefore = s.snapshot().tracks[(size_t) keys].takeLanes.size();
                s.seek (12); ok (s.record(), "record over the main lane's clip with Arrangement Overdub off");
                pumpSyntheticTestDevice (s, blocksPerSecond / 4 + blocksPerSecond / 10);
                ok (s.computerKeyboardNote (65, .8f, true), "play another key");
                pumpSyntheticTestDevice (s, blocksPerSecond / 4);
                ok (s.computerKeyboardNote (65, 0, false), "release it");
                pumpSyntheticTestDevice (s, blocksPerSecond);
                s.stop(); pumpSyntheticTestDevice (s, 8);
                check (pitchesOf() == std::set<int> { 65 } && s.snapshot().tracks[(size_t) keys].takeLanes.size() == lanesBefore + 1,
                       "the take replaces the notes it records over and gets a take lane of its own");
                s.undo();
                check (pitchesOf() == std::set<int> { 64 } && s.snapshot().tracks[(size_t) keys].takeLanes.size() == lanesBefore, "one undo takes it back");
            }
            ok (s.setTrackArmed (keys, false), "disarm Keys");
        }
        std::cout << "Take lanes passed: " << root.getFullPathName() << std::endl; return 0;
    }
    catch (const std::exception& e) { std::cerr << "FAIL take lanes: " << e.what() << std::endl; return 1; }
}
}
