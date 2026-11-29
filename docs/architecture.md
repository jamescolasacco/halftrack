# Halftrack architecture

## Session clip drops

The grid calls `Session::dropSlotsOnNewTracks` with the selected slots, dragged slot, target scene and copy modifier. The engine checks the full selection before creating tracks, copies the source device state, and remaps each clip envelope and rack macro together with its destination devices. The command returns the anchor track’s new ID. It uses the existing undo manager, audio source references and project collection path. [Clip transfer behavior](research/session-clip-editing-contract.md#dropping-clips-after-the-tracks)

## Shared application

One C++20 JUCE application runs on macOS, Windows, and Linux. Tracktion owns edit/playback state, graph scheduling, streaming, recording, and rendering. Halftrack owns commands, its interface, project envelope, and built-in DSP. This is an independent implementation with original assets.

`MainComponent` consumes the message-thread-only `Session` facade. Snapshots are value copies for the UI. Position and audio-clip duration use seconds; MIDI note times use beats as specified below. IDs are persisted strings; array indexes are short-lived lookup conveniences, not persistent identity.

The Session facade owns the Arrangement viewport as a first beat and a visible beat count. The UI converts those endpoints through the tempo map to draw, pan and zoom, and reprojects them when the timeline width changes. The project writer includes that view in saved copies without adding undo or dirty state on navigation. [Measured Arrangement opening range](research/timeline-navigation-contract.md#opening-range-and-window-resizing)

The View menu, its keyboard shortcuts and the two detail-view selector arrows share the clip and device visibility state. Each panel opens independently. The hide/restore command remembers both panels, and a selected clip keeps its active editor while hidden. [Measured View commands](research/clip-view-contract.md#installed-mac-view-menu)

The Arrangement canvas owns the common timeline boundary, track title and mixer columns. Horizontal and vertical track controls use the same Session gain, pan and routing operations. A short project leaves its spare viewport height above the returns and Main. The timeline Main header reuses the same master, cue and output bindings as both mixers. Its ruler aligns the locator, automation and envelope lock commands to the track title boundary. [Track dimensions](research/track-heights-contract.md#installed-mac-arrangement-headers)

The Arrangement mixer splits ordinary and docked return channels into two clipped areas. One set of column positions drives painting, hit tests, keyboard navigation and horizontal scrolling. The channel-strip layout positions routing, sends and faders for each visible section. Main binds its Pre/Post switches to the IDs of the return tracks. [Mixer measurements](research/mixer-sections-contract.md#installed-mac-arrangement-mixer)

The Arrangement volume fader derives drawing and mouse coordinates from a measured decibel scale. Track and Main faders use the same code. Its meter takes independent channel peaks from Session on the UI thread. The pan, send and cue sliders draw their current normalized values around a measured 300-degree arc. [Fader and meter measurements](research/mixer-sections-contract.md#arrangement-fader-and-stereo-meter)

## Poly Synth unison

`src/UnisonVoicing.h` calculates how many notes can sound at once and how many layers belong to each note. Poly Synth applies the resulting note limit at allocation, records the layer count when a note starts and uses the recovered layer ordering to calculate oscillator pitches. On a layout change it releases held and pedalled notes. A release tail keeps its previous layer count. The existing three-layer setting uses the older Halftrack calculation. Source identity, emulated inputs and the boundary of the sound comparison are recorded in the [unison trace](research/analog-unison.md).

`src/SmartVoicing.h` selects a physical voice group using the stored key, MIDI channel, held/pedal state and event order. The note identity survives a silent tail. In monophonic and legato mode Poly Synth instead tracks a 16-entry held-key history and uses the chosen High, Low or Last key priority when an attack or release changes the sounding note. Poly Synth owns 32 noise-source histories and 32 cutoff clocks. After setup, a color edit advances on each enabled source's sample clock. The noise calculation uses Halftrack's seeded generator and the reconstructed conversion and filter. Its editor maps knob position into DSP Hz and interpolates a separate display table for labels and typed frequency. Automation and files keep physical Hz. New instruments use the stock 681.868164 Hz color. An older instrument or preset lacking the color field reopens at 22,000 Hz. [Allocator and noise measurements](research/analog-voice-noise.md)

Poly Synth uses the physical oscillator's separately approximated base period and keyboard ratio in `src/OscillatorPitch.h`. Per-oscillator tuning edits update the affected term. The MIDI-to-pitch path handles the keyboard and bend before adding unison or other modulation. The paired offline instrument fixtures measure both tuning and the audible differences that remain. [Two-rate note captures](research/analog-paired-sine.md)

Each physical Poly Synth sine source accumulates phase in single precision. It interpolates period over 40 frames and samples pitch control on a 41-frame cycle. The source keeps phase across ordinary gates. The first amplifier has independent normalized level and pan following the existing filter and envelope. Oscillator enable and level act before the filter. The native master acts once after the voices are summed. Its stereo output shapes peaks above 2.8 before Halftrack’s independent dB trim. An absent amplifier mode in older project, device preset and A/B state selects the previous gain path. [Source and amplifier measurements](research/analog-paired-sine.md)

Channel Utility computes its two gain targets using a single-precision quarter-wave polynomial normalized at the center position. Parameter changes still use the existing smoothing clock. [Signal path and complete-file checks](research/channel-utility-contract.md#paired-stereo-exports-november-28-2026)

## Persistence ownership

The human-readable XML envelope is `<HALFTRACK version="1">`, containing one engine `<EDIT>` tree. Engine state is the single model for track, clip, note, parameter, and undo operations. Built-in synth settings live in its plug-in state. Save flushes engine state, copies it, collects audio into a sibling `<project> Assets` directory, writes a temporary project, then atomically replaces the target. Referenced media paths become relative to the project. MIDI clips do not require external assets.

Runtime media references use absolute paths. Loading resolves portable paths in the candidate edit before it becomes editable; successful save relinks active sources to collected absolute paths without an undo manager. This keeps detached clip trees retained by undo independent of later project-directory changes and preserves musical redo. The separate copy written to disk uses relative paths inside the project-owned Assets folder. A directory relocation changes the runtime absolute string even when the project basename stays the same, so ordinary native listeners refresh cached audio/proxy state; unchanged saves remain no-ops. Arrangement and slot media share this path. Undo history itself is not serialized. Media restored from history is collected into the new project on its next save.

`writeProject` writes the new version to a temporary file, then, when the target exists, `backUpProject` keeps the version it replaces in the Assets' `Backup` folder with its media attributes (`source`, the video and sample-slot properties) rebased to there and prunes the project's backups to ten, before the atomic replacement; `projectBackups` lists them for File > Backups. See the [contract](research/backups-contract.md).

`saveProjectCopy` is File > Save a Copy. It writes the same document and collects its media beside the copy, but the open project keeps its file, its media's places, its changes and its history. The relink and the saved-state marker are skipped for a copy.

Load parses and validates the envelope into a candidate edit before replacing the active one. Unsupported versions, missing media, and unavailable synchronous external plug-ins produce errors while preserving the active project. Monitoring/arming are reset on load to prevent accidental capture. Unknown asynchronous plug-in failures still need a stronger recovery story; no universal crash-recovery guarantee is made.

Undo/redo uses the engine UndoManager. Continuous UI gestures call `beginEditGesture` / `endEditGesture`; one drag is one undo. Commands name their transactions, which `undoDescription` and `redoDescription` report for the Edit menu and `undoSteps` and `redoSteps` list for View > Undo History, which moves through them with `undo` and `redo`. Clip moves take their span of their track's automation along (`moveTrackAutomation`, with the time commands' curve helpers) unless `lockEnvelopes`; drags move clips with `withAutomation` false and call `moveAutomationWithClips` once at their end. `playRange` plays a range for Play Arrangement Selection and stops it from a 2 ms message-thread watch, as the engine's own section player does at 25 Hz; Stop and Play end the watch. `scrub` and `endScrub` serve the Arrangement's scrub area from a 1 ms message-thread watch too: it makes a quantized jump once the engine's play head (`EditPlaybackContext::getPosition`, closer than the transport's timer-fed position) passes the grid line, landing as far past the target as the play head had passed the line, and loops the grid step while held; Tracktion's own scheduled jumps (`TransportControl::setPosition (time, when)`) are not used because a posted jump cannot be withdrawn. Snapshot dirty state combines engine notifications with an explicit user-edit flag because deferred engine initialization can otherwise clear a just-made edit.

## Threads and boundaries

Project commands and editor lifetime stay on JUCE's message thread. The engine supplies its graph update mechanism; this is not described as a blanket lock-free guarantee. Owned DSP accepts direct control changes through preallocated SPSC queues. The separate QA report states the tested and unverified callback paths. File-browser enumeration uses bounded detached filesystem-only workers with shared results; no worker retains a component or JUCE object. The UI polls current results without waiting for blocked filesystem calls.

Offline export constructs/releases the graph on the message thread, executes the render job on a worker, pumps a modal progress interface, and cooperatively cancels. A cancelled render never replaces the destination. Physical-driver timing and arbitrary third-party DSP remain outside automated synthetic-device evidence.

`cmake/PatchRenderLatency.cmake` corrects two pinned offline-render slicing errors: the writer carries the channel view's frame offset into JUCE, and partial-block latency trimming uses the actual number of dropped frames. The controlled VST3 oracle exercises full-window exports with active edges, including 64-frame clips and latency exceeding a processing block. Exact source pins and limitations are in [dependencies](dependencies.md#tracktion-offline-render-latency-patch) and the [regression evidence](research/export-latency-regression.md).

MIDI-device discovery is deferred while any engine context records. The pinned dependency previously cleared active playback contexts during discovery and discarded captured takes. `cmake/PatchTracktion.cmake` adds a message-thread recording guard with a 100 ms retry, covering automatic discovery and explicit rescans without changing the persisted scan interval. `cmake/PatchInputTakeRescan.cmake` extends the guard to inputs that record while the transport does not, such as Session slot takes. Discovery resumes after stop. The synthetic recording regression deliberately crosses the initial four-second scan deadline, requests another rescan during capture, and verifies both retained audio and post-stop discovery. This does not certify physical device removal or every graph rebuild path. See [the exact patch contract](dependencies.md#tracktion-recording-safety-patch).

`Session::isExporting()` stays true until the render worker and graph scopes have released the edit. During this interval, project, track, clip, note, parameter and transport mutations reject or do nothing; undo/redo and recursive export are also blocked. Read-only snapshots and `cancelExport()` remain available. The UI also guards native menus, keyboard dispatch and application close because a modal progress window still pumps native events. This prevents a reentrant command from replacing a graph that the worker is using.

## Platform seams

JUCE provides CoreAudio/AU on macOS, ASIO/system audio on Windows, and the available Linux audio backends. VST3 is shared. CLAP is planned, not enabled. Separate-process plug-in discovery is configured through the engine. The pinned scanner patch synchronizes IPC replies and connection state, stops callbacks before destroying their storage, and refuses to fall back into the host when its child cannot start. See [source pins and tests](dependencies.md#tracktion-scanner-isolation-patch). On Windows, that serialized scanner worker also queries the retained process handle for confirmed exit; coordinator teardown then bypasses a futile shutdown message while preserving disconnect. Alive-worker timeouts and other platforms keep their existing behavior. The test-only observation and notification-suppression seam has no instance state and is excluded without tests. The project format does not translate an AU state into a VST3 or CLAP state.

## Test engine settings

The application (`Session()`, devices enabled) keeps Tracktion's default settings storage: `Settings.xml` and the engine's `Temporary` folder live in the user application-data folder under `Halftrack`. Test engines (`Session (false, …)`, including those with an injected synthetic device type) use a `PropertyStorage` whose prefs and cache folder is `Halftrack-test-settings-<uuid>` in JUCE's temporary directory, created once per process. Before this, every test process on the machine, in every checkout, shared `Halftrack Tests/Settings.xml` in the application-data folder. Each process's delayed saves overwrote the others' state. Device setups, MIDI enablement, virtual MIDI devices, count-in mode and wave-device layouts carried over between runs.

Test Sessions in one process still share the folder, so a setting one Session saves reaches later Sessions in that process. The folder is removed during static teardown at exit, unless a test storage is still alive; a crash leaves it in the temporary directory. The Session suite starts a second process (`--self-test-settings-probe`) that saves a one-input device setup. The first process then checks that the second removed its folder and that a new Session in the first process opens both generated inputs. The child gets `-ApplePersistenceIgnoreState YES`, so macOS's crash-recovery prompt, which can follow a killed Halftrack process, cannot block it.

## MIDI interface

The engine agent maintains this section alongside `src/Session.h`.

- `TrackInfo.isMidi` identifies an instrument track. `TrackInfo.synth` contains `SynthSettings`: cutoffHz, resonance, attackSeconds, decaySeconds, sustain, releaseSeconds, level, pulseWidth (0–1, default 1), and waveform (0 saw, 1 pulse, 2 sine, 3 white noise).
- `ClipInfo.isMidi`, `startBeat`, `lengthBeats`, and `notes` supplement the existing seconds-based arrangement coordinates. A `MidiNoteInfo` contains stable `id`, MIDI `pitch` (0–127), clip-relative `startBeat`, `lengthBeats`, and normalized `velocity` (0–1).
- `addMidiTrack(name)` creates a track and built-in instrument with no clip. `addMidiClip(trackId, startBeat, lengthBeats)` creates an empty musical clip.
- `addMidiNote(clipId, pitch, startBeat, lengthBeats, velocity)`, `updateMidiNote(clipId, noteId, pitch, startBeat, lengthBeats, velocity)`, and `removeMidiNote(clipId, noteId)` edit actual engine notes by persisted IDs. Invalid IDs or out-of-clip notes return an error. Updates support the existing gesture boundary methods for one undo per drag.
- `updateMidiNotes(clipId, notes)` accepts existing `MidiNoteInfo` IDs and requested values. It resolves native IDs once, rejects missing/duplicate/ambiguous targets and validates every requested value before any transaction or mutation. Empty and native-velocity-equivalent batches are no-ops that retain dirty/redo state. Valid changes share one native transaction and one refresh notification, or join an existing gesture. The single-note update delegates to this path. This is a message-thread validation/history guarantee; it does not claim sample-atomic audio publication.
- `addMidiNotes(clipId, notes, insertedIds)` inserts copied values as a group. Input IDs are metadata only: every inserted note gets a fresh ID distinct from existing target IDs and supplied IDs, returned in input order. All values and the existing 100,000-note insertion ceiling are checked first. Failure preserves the output argument, project, dirty state and redo; an empty valid batch clears only the output argument. Single insertion delegates to it.
- `removeMidiNotes(clipId, noteIds)` resolves every target before mutation, rejecting missing, empty, duplicate-request or ambiguous native IDs. Empty valid requests preserve history. Single deletion delegates to it. Both batch methods share one native transaction/notification or join an existing gesture; these guarantees concern validation and message-thread history, not sample-atomic audio publication.
- Same-pitch overlaps: `addMidiNotes`, `updateMidiNotes`, the note tools and MIDI recording make the notes they add or edit win over the clip's other notes of their pitch (`Impl::resolveOverlaps`). `Impl::floating` keeps, per clip, the floating notes' IDs with the notes they cut short (and their lengths) or took away (their states). The next edit of the same notes restores those first, and `removeMidiNotes` of exactly those notes restores them. `transaction()` clears the sessions unless a floating edit sets `keepFloating`; undo, redo and `setSelectedNotes` with other IDs clear them too. The piano roll reports its selection per clip through `setSelectedNotes`. `addMidiNotes (…, false)` adds without winning, for a copy drag's copies. See the [contract](research/note-overlaps-contract.md).
- `setSynthSettings(trackId, settings)` edits the instrument state and participates in undo/redo. Snapshot reads and commands stay on the message thread. MIDI clips follow tempo changes; note durations remain in beats. Existing gain/pan/mute/solo and external effects apply to instrument tracks.

The built-in instrument uses sixteen preallocated voices, band-limited saw/pulse, sine and deterministic white-noise oscillators, a resonant low-pass filter, and an amplitude envelope. Direct parameter packets cross a preallocated SPSC FIFO and are consumed only at audio block boundaries. If the FIFO fills, the producer retains the latest state and retries outside the callback. The synth callback does not access the model, allocate, take locks, or perform I/O. The surrounding dependency graph is audited separately. MIDI keyboard audition remains unexposed. External MIDI-device capture now uses the native input scheduling path described below.

Pulse width maps its normalized value to 0–50% duty; default 1 retains the original square sound. The pulse removes its DC component, with zero width producing zero oscillator input (existing filter/envelope tails still decay). Width is stored even when another waveform is selected; its native control is enabled only for Pulse. Existing version-1 projects missing the field default to 1. Commands reject nonfinite/out-of-range values without an edit, while loading native plug-in state follows the existing finite-clamping/fallback policy. All new fields use the same native undo state and fixed-size FIFO. Parameter edits retain voice histories.

Noise uses an original xorshift32 generator (13/17/5 shifts), one nonzero state per voice, and top-24-bit conversion to [-1, 1). The seed combines note age, pitch and channel; full reset restarts age and reproduces offline renders, while repeated notes and different channels receive distinct seeds. No reference noise sequence or exact sound match is asserted. Independent direct-form filter fixtures cover sine/noise; coherent harmonic tests cover pulse width; full engine exports verify controls, undo and persistence. See [the oscillator contract](research/synth-oscillator-contract.md).

The supported MIDI controller state is channel-local sustain and pitch wheel. CC64 releases pedal-held notes only on a down-to-up transition; repeated pedal-up messages do not restart an existing envelope. CC123 (All Notes Off) follows ordinary note-off release and sustain behavior, whereas CC120 (All Sound Off) clears that channel immediately; neither changes its wheel state. CC121 releases the sustain pedal and centers pitch wheel without cutting held keys or changing patch settings. The host's separate emergency/reset flag clears voices and all supported controller state.

`SubtractiveSynthDSP::pitchWheel(channel, value)` accepts channels 1–16 and values 0–16383, with center 8192. The fixed range is ±2 semitones; separately normalized negative/positive halves reach both endpoints. Sixteen fixed ratios retain the state for subsequent notes. Existing held, sustained and releasing voices change increment while preserving phase, filter, envelope and original note-off identity; frequency remains capped below Nyquist. The native callback applies wheel messages at their rounded sample timestamp, including messages at the end of a processing block. Invalid direct inputs leave state unchanged. No model access, controller allocation or new thread handoff is introduced.

The [processing-boundary regression](research/synth-processing-boundaries.md) compares actual plug-in output across 44.1/48/96 kHz, four initial waveforms and fixed/mixed host blocks. It covers rounded end-of-block events, varying MIDI/destination offsets, partial final blocks and latest-packet application at agreed parameter boundaries while voices persist. Its sample-by-sample DSP timeline checks adapter timing and state continuity; independent sound fixtures remain separate.

Bend range editing, aftertouch, RPNs, MPE, controller lanes and external MIDI output routing remain separate work. These are explicit synth semantics checked with original PCM fixtures and callback timing tests; no paired reference-device comparison is claimed. The 14-bit wheel, center value and controller numbering follow the [MIDI Association message summary](https://midi.org/summary-of-midi-1-0-messages); the range and endpoint normalization are Halftrack defaults.

## Piano-roll note clipboard

Copy/Cut/Paste/Duplicate use copied note values in an application-local clipboard that survives clip changes. The ruler sets an orange insertion cursor; left/right arrows move it on the grid when no notes are selected. Paste preserves relative geometry, selects exactly the fresh IDs returned by `addMidiNotes`, and advances the cursor by the group extent. Duplicate starts after the selected extent rounded upward to the current grid. Cut and Delete use one validated `removeMidiNotes` call; failed operations preserve notes, selection, cursor and prior clipboard. Paste/duplicate cannot silently trim or extend clips. Focused text editors keep their ordinary commands. Editor selection and insertion position are not musical undo state or project content; new clips reset them, and a shorter current clip clamps the cursor.

## Piano-roll group editing

Selection uses stable note IDs and a separate primary note. Shift-click toggles membership; Shift-drag from empty space adds intersecting notes while ordinary clicks retain drawing. Cmd/Ctrl+A selects the clip's notes and Escape clears. Clip changes clear selection, while same-clip reload/undo prunes missing IDs. Selection is transient editor state. Body drags and arrows apply a common bounded time/pitch delta; right-edge drags apply a common length delta. Existing notes shorter than the normal mouse minimum retain their own shorter floor. Infeasible group intervals leave every note unchanged. Velocity explicitly sets the selected notes to the displayed value.

The editor copies IDs/values before model calls, uses `updateMidiNotes` once per update, and refreshes afterward. The facade rejects an invalid later note without partially changing earlier notes, including accepted loaded-overhang cases. A completed drag, velocity gesture or group deletion is one undoable edit. Physical OS input dispatch remains distinct from component-handler tests and rendered layout checks.

## Reverse-engineering evidence boundary

Research tools live under `scripts/`; they are not linked into the application or invoked on the audio thread. `inspect_macho.py` reads universal/thin arm64 and x86_64 Mach-O metadata with strict bounds checks and records exact hashes, sections, symbol classes and declared function starts. Its fixtures are original synthetic binaries. Named text symbols are candidates, not proven function boundaries. Output files are create-only.

Reference copies, metadata inventories, persistent Ghidra projects and pseudocode stay under ignored `artifacts/reverse-engineering/`; local tool distributions stay under `.deps/reverse-tools/`. Selected static results become independently written behavior hypotheses, then observable tests and original application changes. Analysis coverage, render equivalence and hardware timing are separate evidence. A recovered function count never becomes a completed-feature count. See the [toolchain](research/reverse-engineering-toolchain.md), [vetted skills](research/reverse-engineering-skills.md) and [measurement design](research/behavioral-parity-measurement.md).

## Track mixer normalization and compatibility

New audio/MIDI tracks use the registered `halftrack-mixer` plug-in type, a narrow engine `VolumeAndPanPlugin` subclass. It preserves engine automation, smoothing and fader range, selects the sinusoidal law, then multiplies the first two output channels by sqrt(2) for unity-center normalization. The master retains its existing type. Existing serialized `volume` mixers retain their previous linear law, including after save/reopen; there is no automatic project migration. Mute/solo changes write the engine's state properties through its UndoManager so these edits participate in undo/redo.

The mixer callback's own bounded multiplication is included in the source audit. The inherited engine callback retains the separately documented locking limitation; this is not a whole-host real-time certification. Complete fixture-window render tests include silence and channel isolation; active clip-edge transients require their own comparisons.

`ExportSelectedFunctions.java` is a separate offline Ghidra script: explicit addresses, create-only output directory, finite preparation/decompile timeouts and per-address outcomes. Its outputs are local research evidence, never build inputs to Halftrack.

## Session launcher interface

Empty-slot contract: an empty slot is a scheduled silent takeover of its track, including arrangement-only and completely empty tracks. It uses the same global boundary as a scene's populated cells, then retains ownership across Stop and graph rebuilds until Return to Arrangement. Stop, relocation, project replacement and Return cancel pending silent takeovers. Launches remain transient performance commands; structural undo and portable project contents are unchanged.

The engine agent owns this section and `Session` launcher commands. `Snapshot.scenes` contains ordered `SceneInfo { id, name }` entries. Every `TrackInfo.slots` has the same number/order as the scenes. Each `SlotInfo` has a persistent slot `id`, `hasClip`, a reusable `ClipInfo clip`, and engine-observed `playing`, `queued`, `stopQueued` flags. `playPositionBeats` is the engine-played clip-local loop position, or -1 when inactive/unknown. `TrackInfo.launcherActive` reports launcher ownership of that track. `Snapshot.launchQuantisation` is `Session::LaunchQuantisation::{none,beat,bar}`. New projects begin with eight empty scenes and bar quantisation, without an undo entry or dirty flag. Existing project scene counts are preserved.

All commands return `juce::Result` and run on the message thread: `addScene(name={})`, `removeScene(index)`, `renameScene(index,name)`, `importAudioToSlot(file,trackIndex,sceneIndex)`, `addMidiClipToSlot(trackId,sceneIndex,lengthBeats=4)`, `clearSlot(trackIndex,sceneIndex)`, `launchSlot(trackIndex,sceneIndex)`, `launchScene(sceneIndex)`, `stopLauncherTrack(trackIndex)`, `stopAllLauncherClips()`, `returnToArrangement()`, and `setLaunchQuantisation(value)`. Import/create rejects occupied slots; Clear is an explicit undoable edit. Slot MIDI note edits use existing clip-ID methods and the same piano-roll model. Creating/deleting/renaming scenes, creating/clearing clips, notes, and quantisation are engine undo transactions. Performance launch/stop commands are transient controls rather than structural undo edits.

Slots are native engine clip owners, separate from arrangement clips. Their source media participates in project collection and missing-file validation. Quantised scene launches compute one engine monotonic-beat boundary across tracks; empty cells stop existing session clips and silently take ownership of arrangement-only tracks at that boundary. Launching a clip stops other slots on that track at the same boundary. None starts/stops at the next engine processing opportunity; Beat and Bar use the engine tempo map. If a transport loop wraps before the next grid point, launch at its first contained grid point; if the loop contains none, use its start. Launching from stopped starts the transport immediately. Stop and relocation cancel active and queued launcher handles while preserving track ownership until Return. Looped clips remain in native launcher playback. View changes do not change playback ownership. Return to Arrangement explicitly cancels launcher activity and restores arrangement tracks. Export continues to mean the arrangement; session performance recording/export is separate work.

Scheduling uses Tracktion `LaunchHandle` and graph processing, never a UI timer. `cmake/PatchClipLauncher.cmake` verifies and patches four pinned native source files. A lock-free atomic ownership word on each track retains takeover independently of message-thread publication and graph rebuilds. Its low bit records ownership and upper bits record the Return generation. Audio claims only at a queued launch boundary after native processing reports playing, using compare/exchange against the captured generation; cancellation precedes Return generation changes. Thus an old playing handle cannot reclaim ownership merely because consuming its queued stop was delayed. The message-thread timer publishes the latched state for engine model consumers. MIDI boundary note-offs apply to MIDI-only inputs as well as audio inputs; merged events use the pinned nonallocating stable sort, with note-offs ordered before other events at the same timestamp. A per-track native `LaunchHandle` schedules silent takeover; an actual change in its played start claims ownership through the same generation check. The graph retains a switching node for empty tracks with slots, queued/active silence, or retained ownership, including after all scenes are removed. Return cancels this handle before releasing ownership. The dependency's existing launch command/advance path contains its own synchronization; no blanket lock-free claim is made.

The synthetic-driver suite measures audio boundaries at 120 and 90 BPM, loop wrap, sub-bar loops, stopped transport, repeated audio/MIDI clips, exclusive switching, stopped/returned ownership, graph rebuilds, silent takeover of arrangement-only/source-free tracks, source insertion after takeover, all-scenes removal, cancellation before a boundary, and held-note handoffs including equal pitches. Its delayed-stop test models the old-playing-handle state deterministically; it does not force a native mutex miss. Scene onset alignment is established for serialized command submission. Native per-handle scene enqueue is not an atomic batch: a simultaneous device callback can divide a None scene, or a scene submitted too close to its target, across processing blocks. This concurrency limitation remains open. Native hardware timing, tempo changes during an already queued launch, session recording, per-clip quantisation and follow actions remain unverified or unimplemented.

## Controlled plug-in verification

Test-only plug-in fixtures are original source, built with the application, and never discovered from personal plug-in directories. The gain processor builds as VST3 on all platforms and AUv2 on macOS. The macOS test registers its generated `.component` with `AudioComponentRegister` inside each test process, including the scanner child; it does not install anything into a Components folder. The helper validates bundle identity, component metadata and factory, and retains the loaded bundle while registered. Normal startup has no test registration when its test environment variable is absent; builds without tests omit the helper entirely.

A device-free scanner engine discovers the AUv2 identifier through the real child process. Constructor process IDs prove discovery did not instantiate it inside the host. A separate device-free Session then exercises normal insertion, processing, state save/reopen, bypass, re-enable and removal. Seven stereo 48000-frame renders compare every finite sample, including active clip edges; the initial macOS pass took 6.75 seconds with maximum error 1.19e-7. This establishes the original AUv2 fixture path. AUv3 discovery remains disabled, and arbitrary vendor plug-ins, native AU editor behavior and physical audio deadlines require separate evidence.

## Plug-in editor and asynchronous creation lifecycle

Editor ownership stays on the message thread. The Session command reports a loading/error state instead of opening a blank window. `setPluginEditorsShown` hides and shows every open device window together, as the reference's View > Plug-In Windows does, keeping the windows; `pluginEditorsShown` reports it, and opening any editor (`Impl::showWindow`) shows them again. The native window factory also requires a ready processor. Halftrack hosts either its custom editor or JUCE's generic parameter editor, notifies the processor via `editorBeingDeleted` before content destruction, and closes the editor before the engine retires its processor.

The pinned asynchronous lifecycle patch clears failed loading state and refuses to initialize a detached plug-in through the edit's UndoManager. If undo/redo reattaches that cached object, its existing track hook resumes initialization. This preserves redo history and prevents late creation from reopening removed editors. The original nine scenarios also check attached completion against unrelated redo history. Four further deterministic worker scenarios queue the returned processor and error through the JUCE message manager before checking the weak target or touching edit state. Success/failure, undo before delivery and Session destruction before delivery now pass locally; these original fixtures do not establish arbitrary vendor compatibility. Exact pins and teardown evidence appear in [dependencies](dependencies.md#tracktion-asynchronous-plug-in-lifecycle-patch).

## Sends and returns facade

All methods below run on the message thread. `Session::SendMode` is `pre` or `post`.
`addReturnTrack(String name = {})` creates a return at unity gain, center pan and Post;
new projects have no returns. `setTrackSendGain(int sourceTrackIndex, const String&
returnTrackId, float decibels)` accepts finite -100 through 0 dB, with -100 meaning
exact Off. `setReturnSendMode(const String& returnTrackId, SendMode)` changes the tap
for every source feeding that return. Destination identity is the native stable
track ID; renaming and list position never retarget a send.

`TrackInfo::isReturn` identifies returns without changing existing track indices.
`TrackInfo::sendMode` describes a return's destination-wide tap. Ordinary tracks
report `TrackInfo::sends` in return-track order, each `SendInfo` containing
`returnTrackId` and `gainDb`; an absent native send is reported as Off. Returns
report no outgoing sends. Existing track gain, pan, mute, solo, rename, plug-in and
remove methods apply to returns. Recording, input assignment and clip operations
reject returns; scene launches and launcher stop-all skip them.

A return is a native AudioTrack with `halftrackReturn`, `halftrackReturnBus` and
`halftrackReturnSendMode` properties and one first-position AuxReturnPlugin. Its
signal order is return input, external effects, track mixer, meter. Ordinary
tracks use instrument, external effects, Pre sends, track mixer, Post sends,
meter. Each lazily created native AuxSendPlugin retains its own ID and records
`halftrackSendReturnID` plus the matching native bus. Surviving bus identities do
not change when another return is removed. Return deletion also deletes its sends
in the same engine undo transaction; mode changes move existing sends around the
mixer, preserving identity and gain. Gesture boundaries group level edits. `cmake/PatchEditSort.cmake` exposes narrowly scoped native pending-sort delivery; Session drains root/subtrack TrackLists and track/slot ClipOwners before a new transaction, after mutations and before a gesture closes. This retains native undo actions inside the initiating edit, including when an export later dispatches the message loop. No general message pumping is added.

Pre taps follow source effects and precede source volume, pan and explicit mute;
Post taps follow those controls. The source remains dry-muted in either case.
Return solo retains incoming feeds, and ordinary-track solo retains its return
effects. For combined solos, a feed is selected when no track is soloed, its
source is soloed, or its return is soloed; explicit source mute then suppresses
Post feeds only. Every return output stays audible when any ordinary track is soloed, preserving existing effect tails even without a current feed.
This combined-solo rule is a documented Halftrack default, not measured reference
parity. Return mute silences that return's output. Return-origin sends, feedback,
return-to-return routes and alternate hardware outputs are not exposed.

The native engine processes muted source content so Pre sends and return solo
remain audible; this costs CPU for muted instruments and effects. Derived send
enabled states and return solo-isolation states are recomputed on the message
thread after routing, mute/solo, load and undo/redo, using non-undoable native state
writes and supported graph rebuilding. They do not change the user's send level
or run model traversal in the audio callback. Engine callbacks retain the
separately documented dependency real-time limitations.

Version-1 projects persist the native route tree. Canonical nonzero route/slot identities, track identity collisions, bus, gain,
mode, plug-in order, return clip restrictions, input aliases, return main outputs routed to tracks and
virtual-input back-routing are checked before
constructing a candidate Edit. Invalid loads preserve the active edit and undo
history. The standalone send/return acceptance suite uses original generated PCM
and plug-ins to verify full-window finite output, independent mix/pan formulas,
undo, portable reopening, malformed routing, and compensated aux paths. Runtime
verification results are recorded in progress when that suite has run.

The selected tap is shared by all sources feeding a given return. The arrows below show the available signal paths; each send uses either Pre or Post.

```mermaid
flowchart LR
    Source[Audio clip or instrument] --> FX[Source effects]
    FX --> Pre[Pre tap]
    Pre --> Mixer[Source volume / pan / mute]
    Mixer --> Post[Post tap]
    Post --> Main[Main mix]
    Pre -. Selected Pre send .-> ReturnFX[Return effects]
    Post -. Selected Post send .-> ReturnFX
    ReturnFX --> ReturnMixer[Return volume / pan / mute]
    ReturnMixer --> Main
```

## Track output facade

`Session::TrackOutput` is `{ OutputKind kind; String trackId; String port; int midiChannel; }`, with `OutputKind` `master`, `sendsOnly`, `track`, `midiPort`, `external` or `group`; `TrackInfo::output` and `GroupInfo::output` report it (`Impl::describeOutput`). `setTrackOutput (id, TrackOutput)` takes a track's or group's id and runs on the message thread as one undo step; it is refused while recording or exporting. `outputDestinations (id)` lists the identities of the audio tracks it may play into, excluding returns, MIDI tracks and tracks whose sound already reaches it (`Impl::feeds`, which follows outputs, groups, sends, track inputs and sidechains). A grouped track or group whose output is not `group` carries `halftrackOutsideGroup`, which `cmake/PatchGroupOutputs.cmake` reads so the engine leaves it out of its group's sum; `Impl::normaliseGroupOutputs` keeps the property with the tracks' places after grouping, ungrouping, moves, pastes and duplicates. The native `TrackOutput` stores the route: the default device, `(none)` for Sends Only, or `track N`, resolved by the engine to the destination's identity. Live playback processes a `(none)` track as a sink so only its sends are heard; `cmake/PatchRenderSendsOnly.cmake` gives renders the same graph. See the [routing contract](research/routing-contract.md).

## MPE

Note expression lives in the engine's PITCHBEND, TIMBRE and PRESSURE children of each note, read into `MidiNoteInfo` and written by `setMidiNoteExpression` and `addMidiNotes`. A clip's MPE mode follows whether any note has expression. MPE playback sequences ramp the curves and add RPN 0 for each note's channel in the engine behaviour's playback hook. Per-input MPE recording is the engine's `recordToNoteAutomation`. See the [contract](research/mpe-contract.md).

## Slicing

`sliceToNewMidiTrack` builds the new track from existing commands inside one edit gesture: a MIDI track, a Drum Rack, a pad per slice whose Sampler Start and End frame the slice, and a MIDI clip of the slices' notes. A failed step undoes the gesture. Transients come from `warp::findTransients`, the detector Beats warping uses. See the [contract](research/slicing-contract.md).

## Warp modes

`WarpSettings` carries the mode and each mode's settings; `setAudioClipWarp` maps Beats, Tones, Texture and Complex Pro to the engine stretcher modes that `cmake/PatchWarpModes.cmake` adds, and their settings to the stretch options' four Halftrack values. `src/WarpStretchers.*` holds the stretchers, registered with the engine when a Session starts. They allocate when created and not while processing. Transposition is part of `AudioClipSettings`, kept in clip properties and applied as the clip's pitch change. See the [contract](research/warp-modes-contract.md).

## External Sync

Session opens inputs whose Sync switch is on with JUCE's MIDI input, beside the engine's own, and passes their clock and transport messages to the message thread through a fixed ring, as the Mackie surface does. There it reads the clock's tempo, keeps the clock's position, and sets the tempo through the same tempo change that keeps rack automation on its beats, without an undo manager. See the [contract](research/midi-ports-contract.md#external-sync-2026-10-22).

## Video

`video` (in `src/VideoMedia.*`) reads, writes and muxes movies through AVFoundation on macOS. On other systems it reports that movies are unsupported. A video clip is an audio clip with a `halftrackVideo` property naming its movie, resolved through the edit's file path resolver. Session collects the movie on save as it collects audio sources. The interface's Video window uses JUCE's `VideoComponent` and follows `Session::videoAt` from the window timer. See the [contract](research/video-contract.md).

## Recording latency

The engine places takes by the device's reported latency and each input's record adjustment. The Session sets every audio input's adjustment from the Driver Error Compensation preference whenever recording starts, and reports the device's latency through `audioLatency()`. The input placement patch aligns input stamping with the output rendered in the same callback. See the [contract](research/recording-latency-contract.md).

## Clip loops

`ClipInfo` reports a MIDI or warped audio clip's content start and loop in content beats. `setClipLoop` and `setClipBeats` translate them into the engine's loop range and offset: while a clip loops, the engine counts its offset from the loop's start. The interface shares a few content helpers (`contentEndBeat`, `contentSpans`, `sourceSecondsAt`) so the Arrangement, note editor and waveform draw and edit the same content. See the [contract](research/clip-loops-contract.md).

## Time selection clipboard

The Session keeps a range clipboard beside its single-clip ones: whole copies of the clips overlapping the range, by track, with temporary copies of their audio. Pasting inserts the copies and cuts them back to the range inside one transaction, using the same split rules as Split, so copying never edits the project or its undo history. See the [contract](research/arrangement-selection-contract.md#cut-copy-and-paste-of-a-time-range-2026-10-22).

## Tempo and transient analysis

`tempo` (in `src/TempoDetection.*`, independent of the engine but for the transient detector it shares with Beats warping) finds a sound's tempo and first beat. It works from an onset curve built a block at a time, so a file is never held whole. Session's `analyse` reads a file once while it is unchanged and keeps its transients and estimate in memory, for at most 256 files. Auto-Warp Long Samples reads the estimate on import; `audioClipTransients` gives the clip view the transients. The analysis runs on the message thread at import or when a warped clip is first shown, about 0.2 s for a three-minute file. See the [contract](research/warp-contract.md#tempo-and-transient-analysis-2026-10-22).

## Re-Pitch

`WarpMode::repitch` keeps a warped clip's auto tempo with its time stretcher disabled and sets the `halftrackRepitch` property, which `cmake/PatchRepitch.cmake` reads so the engine resamples the clip rather than stretching it. Warp markers are paused as with Warp off. See the [contract](research/repitch-contract.md).

## Clip envelopes

`setClipEnvelope` writes one envelope of a clip to the engine's clip curve modifiers (one per control, with absolute, relative and scaling curves). Automation uses the absolute curve, volume modulation the scaling curve and other modulation the relative curve, so a control's modes keep separate timing. `ClipInfo::envelopes` reads them back in Session units. Mixer targets keep the manual-level baseline used by track automation, because the engine writes modulated levels into the fader's stored value during playback. Native devices mark controls with modifiers as modulated and read them every block. See the [contract](research/clip-envelopes-contract.md).

## Note chance

`MidiNoteInfo::chance` and `velocityRange` are `halftrackChance` and `halftrackVelocityRange` note properties. Halftrack's `Behaviour` reports 64 playback variations for a clip whose notes use either, and builds each from a copy of the notes: a note is kept when `noteRoll (identity, pass)` is below its chance, and its velocity moves by the pass's share of its range. `cmake/PatchMidiVariations.cmake` lets the engine build and cycle those sequences per loop pass. See the [contract](research/note-chance-contract.md).

## Session Record

`sessionRecord (sceneIndex)` records empty slots through `recordSlot` and adds `Impl::Overdub` entries for armed MIDI tracks whose slot holds a MIDI clip, launching it if it is not playing. The Capture MIDI tap's `captureNote` hands each note on an armed track to `overdubNote`, which places it from the launch handle's played range and the sync point and adds it at its note-off. `cancelLaunches` clears the overdubs. `Impl::takesStart` holds the stopped transport's position while `sessionRecord` or `launchScene` starts several takes. The engine starts the transport inside the first take's `startRecording`, so each later `recordSlot` uses that position rather than a launch boundary. With `Preferences::startRecordingOnSceneLaunch`, `launchScene` calls `recordSlot` for armed tracks whose slot in the scene is empty, and queues the rest as before. See the [Session recording contract](research/session-recording-contract.md#session-record-and-overdub).

Session automation recording shares the capture path. The setters ask `Impl::capturing (key)`, which holds while Arrangement capture runs or `sessionCaptureTarget (key)` finds a clip: with Automation Arm on during Session Record, the overdub clip of the control's track, or with `Preferences::sessionAutomationArmedOnly` off any playing Session clip. `capture` hands such moves to `sessionCapture`, which places them at the clip's loop position from its launch handle's played range and keeps a `SessionPass` per lane key. `writeSessionPass` rebuilds the clip's automation envelope through `setClipEnvelope` (as an internal write inside the current undo step). Touch passes end in `finishCaptures (true)` at the gesture's end, and `endSessionPasses` ends the rest when Session Record stops or launches are cancelled. A track recording a new take has no clip yet: `takeCapture` keeps its moves as `TakePass`es, beats from the take's start, sets the control directly, and `completeSlotRecording` hands them to `writeTakeAutomation` once the take's clip exists. See the [automation capture contract](research/automation-capture-contract.md#session-clips-2026-10-26).

Overrides cover Session clip automation through the engine curves' bypass flag. `overrideLane (key)` switches the control's Arrangement lane off and bypasses the automation curves `clipAutomationCurves (key)` finds in its track's Session clips; `reEnableControl (key)` undoes both in the current undo step, and `overriddenLanes` lists bypassed clip curves by their controls' keys. `queueTrack` calls `reEnableLaunchedAutomation` for the clip it launches, clearing the bypass of the controls that clip automates without an undo step. The [clip automation bypass patch](dependencies.md#tracktion-clip-automation-bypass-patch) makes a bypassed clip curve leave its parameter alone on the audio thread (an atomic read) and in message-thread value queries.

`captureMidi` takes the tracks whose latest kept note started within 5 ms of the latest, trims each history with `capturetempo::trimHistory`, and for notes played with the transport stopped runs `capturetempo::capture` (`src/CaptureTempo.cpp`, pure functions compiled without fused multiply-adds) with the context it derives from the other tracks' clips, the tempo map and `Impl::captureTempoBefore`/`captureTempoAfter`. It builds each clip through the public edits inside one gesture (create with room for the content, add notes, `setClipLoop`, `setClipBeats`), then sets the tempo with `setTempo`, in a second gesture when the context weighed it against other clips; the engine's tempo change keeps clips, the insert marker and the loop on their beats. Session captures pick the reference's scene and launch the new clips after the undo step. See the [Capture MIDI contract](research/capture-midi-contract.md).

`heldInputNotes (trackId)` flushes the capture taps and returns that track's kept notes that have no note-off yet, in pitch order. The piano roll's `stepRecord` uses it for step recording: it adds, lengthens and removes notes through the ordinary note edits, so each step is one undo step, and remembers only the last step's note ids and pitches. See the [Capture MIDI contract](research/capture-midi-contract.md#step-recording).

Default clip fades are flags on an audio clip's state (`halftrackDefaultFadeIn/Out`), set from `Preferences::createFadesOnClipEdges` when a clip is created or split. A process-wide mirror of the preference serves the free split helpers. Nothing derived is stored. `ownFades` and `clipFades` compute an edge's effective length and curve, and a crossfade with the clip ending where it starts, from the clip and its neighbours. The engine's two `PatchClipFades` hooks, which `Behaviour` answers, make playback and every render use them, and `audioSettings` reports them. See the [clip fades contract](research/clip-fades-contract.md).

Audio outputs are the engine's wave output devices, one per output pair or mono channel. A track's Ext. Out is its `TrackOutput` set to an output's name, which the engine resolves. The master is whatever plays to the engine's default wave output, so Master Out sets that default (`applyMasterOutput`, from the project's `halftrackMasterOutput`, whenever an edit is installed). See the [output routing contract](research/output-routing-contract.md).

`rescanPlugins` runs a `PluginSourceScan` thread over the sources in `Preferences`. It drives a `juce::PluginDirectoryScanner` per format against the engine's plug-in list, whose custom scanner hands each file to the out-of-process scanner when the engine allows it. It removes types outside the sources first. An `AsyncUpdater` finishes the list and notifies the Session on the message thread. `~Impl` resets the scan before the engine goes, so a running scan is cancelled and joined. See the [plug-in sources contract](research/plugin-sources-contract.md).

`notePreview` and `setNotePreview` keep the MIDI editor's Preview switch as an edit property, set without undo, like the editing grid. `previewNote` injects note-ons and note-offs on channel 1 into a MIDI track through `te::AudioTrack::injectLiveMidiMessage` and records them in `Impl::previewing`, so `stopNotePreviews`, switching Preview off and loading a project can end them. `newProject` drops the record along with the old Edit. The piano roll's `sound` and `silence` keep the notes it started, at most eight, and end them on mouse-up or after 200 ms for arrow transpositions. See the [Preview contract](research/note-preview-contract.md).

Draw Mode is window state (`Impl::drawMode`), not saved with the project. The piano roll's `addNote`, `drawNotes` and `eraseAt` edit through `addMidiNotes` and `removeMidiNotes` inside one edit gesture per press, so a double-click or a whole drawing drag is one undo step. Envelopes draw through `arrangementAutomation::Drawing`, which rebuilds a lane's points from its original breakpoints and the cells drawn so far; the Arrangement writes each step inside the drag's gesture, and clip envelopes and the velocity lane preview until release and commit once. See the [note drawing contract](research/note-drawing-contract.md).

## Audio engine switch

`setAudioEngineEnabled (false)` calls `stop()`, which keeps takes and cancels launches, then `AudioDeviceManager::closeAudioDevice()`; `true` calls `restartLastAudioDevice()`. `Impl::engineOff` only selects the message the device checks give; `isAudioEngineEnabled()` is true whenever a device is open. See the [contract](research/audio-engine-contract.md).

## Preferences

`Session::Impl` reads the preferences file when the Session starts and writes it atomically on each change. New Session clips take their launch defaults in `applyLaunchDefaults`. Imports apply the warp preferences through `setAudioClipWarp` inside one edit gesture, so each stays one undo step. The UI's arm and solo handlers read the exclusivity settings. See the [contract](research/preferences-contract.md).

## Browser index

`ValueSlider` (in `src/ValueControls.h`) is every knob and fader in the interface: a `juce::Slider` that drags at a tenth of its rate with Shift. `MainComponent::Impl` remembers the slider clicked last and gives it the value keys (`valueKey`): arrow steps, Delete to its default or its `onReset`, and typed values in a field over it, each as one drag gesture. `ValueField` is a number field: a `juce::Label` whose parts, the runs of digits in its text, drag by steps that its owner turns into values (`onDrag`), within one edit gesture. See the [value controls contract](research/value-controls-contract.md).

`themes` (in `src/Theme.*`) maps every interface colour, authored for Dark, into the current theme. Named palette colours are `themes::Colour` values that resolve when used; literal colours go through `themes::colour`. `themes::apply` recolours the colours components set on themselves, keeping their Dark originals. `MainComponent` sets the saved theme before building its components, and `Impl::applyInterfaceLook` follows the preferences' theme and zoom. See the [themes contract](research/themes-contract.md).

`scripts/evidence_report.py` ties the capability ledger to the tests: [docs/evidence-map.md](evidence-map.md) names each PARTIAL row's suites, the script checks the map against the ledger and CMakeLists.txt, and in CI it turns CTest's JUnit output into per-row evidence. See the [regression evidence contract](research/regression-evidence-contract.md).

`inputpermission` (in `src/InputPermission*`) reads and requests the system's audio input permission: AVFoundation on macOS, always granted elsewhere. `Session::Impl::hardwareInputAllowed` gates arming, monitoring and recording of hardware wave inputs on it. Sessions without devices, and tests through `setInputPermissionSource`, use a stand-in. See the [input permission contract](research/input-permission-contract.md).

`buildinfo` (in `src/BuildInfo.*`) reports the CMake project version and the source commit that `cmake/WriteBuildInfo.cmake` writes to a generated header at each build. `--version` and About Halftrack show them. See the [packaging contract](research/packaging-contract.md).

`mackie` (in `src/MackieControl.*`, independent of the engine) reads and writes the Mackie Control protocol. Session opens a surface's MIDI ports itself, outside the engine's MIDI devices, and hands its messages to the message thread through a fixed ring. It acts on them through its own public edits and sends feedback from a 20 Hz timer, only what changed. See the [contract](research/control-surfaces-contract.md).

`packs` (in `src/Packs.*`, independent of the engine) reads, verifies, installs and uninstalls Halftrack content packs in a folder the UI chooses: the User Library's Packs folder. See the [contract](research/packs-contract.md).

`similarity` (in `src/SoundSimilarity.*`, independent of the engine) measures sounds and ranks them by distance on a library's own scale. Its `FolderIndex` measures a folder on a detached worker that owns its shared state, as `BrowserIndex` does, and the browser's Show Similar Files reads it from the window timer. See the [contract](research/similarity-contract.md).

`BrowserIndex` (in `src/BrowserIndex.*`, independent of the engine) indexes a folder tree on a detached worker that owns only standard-library data and a shared `Scan` record, so a blocked filesystem call can outlive the browser. A global count limits outstanding scans to four. The UI starts it with each folder listing, polls its status from the window timer, and searches it on the message thread under the scan's mutex. See the [contract](research/browser-index-contract.md).

The browser's Places keep their folders in `Preferences::userFolders`, absolute paths in the order added, written as `USERFOLDER` elements of the preferences file; File > Open Recent Project's list is `Preferences::recentProjects`, written as `RECENTPROJECT` elements, which the UI updates when the snapshot's project file changes. `resetPreferences` keeps both lists. `setPreferences` sends a change message without marking the project changed, as preferences, Lock Envelopes among them, belong to the application. The Current Project place lists `Session::projectAssets`, the folder the project's media is collected into. A place is listed and searched with the same folder scan and `BrowserIndex` as Samples, with the place's folder as the top. See the [contract](research/browser-places-contract.md).

## Hosted instruments

`Session::addPlugin` puts an instrument plug-in where `Impl::instrument` finds the track's instrument, and marks its state with `halftrackInstrument`. `Impl::hostedInstrument` then finds it, so native instrument replacement and effect insertion treat it as the instrument. Effect plug-ins join the end of the chain through `Impl::chainEnd`, which `addNativeEffect` and `addUtility` share: before the track delay, sends and mixer, or for a MIDI effect immediately before the instrument. The snapshot reports it as a plug-in with `isInstrument`, and the UI hides the built-in synth panel. See the [contract](research/plugin-timing-contract.md).

MIDI output ports are the engine's `MidiOutputDevice`s. The Track switch is a Halftrack item in the engine's `midiout` settings; Sync is the device's own clock setting; the device is open while either is on. A MIDI track without an instrument (`removeTrackInstrument`) can output to a device by name with `halftrackMidiOutChannel`. `cmake/PatchMidiPorts.cmake` adds the channel node, the closed-by-default outputs and the port filter that test Sessions use through the Session constructor's port prefix. `Impl::instrumentArrived` returns such a track to Master when an instrument is added. See the [contract](research/midi-ports-contract.md).

A hosted plug-in's sidechain uses the engine's own state: `sidechainSourceID` and the channel wires, which `wireSidechain` connects on the first choice. Halftrack adds two properties: `halftrackSidechainTap` and `halftrackSidechainOff`. `cmake/PatchSidechainTaps.cmake` makes the node builder read the source's track-input tap buses and skip switched-off sidechains. `GrooveWatcher` also restarts playback when either property changes, undo included. `Impl::feeds` follows sidechains, so track inputs, outputs and sidechain sources refuse loops alike. Removing a track clears the sources that named it, and `validateSidechains` refuses projects naming missing tracks. See the [contract](research/plugin-sidechain-contract.md).

## Audio device loss

`Session::Impl::DeviceWatch` listens to the device manager. It keeps the chosen device and its setup. When that device leaves the device type's list, it stops the transport and leaves a notice. The `DeviceStopWatch` restart resume skips a device that is not the chosen one, so the fallback never resumes playback. When the chosen device is listed again, it is reopened with `setAudioDeviceSetup`. The UI shows notices from `takeDeviceNotice` in its status line. See the [contract](research/audio-hardware-contract.md).

## Key Map Mode and mapped buttons

Key mappings are a `HALFTRACKKEYMAP` child of the Edit, beside the MIDI map, and are validated on load. `Session::isButtonTarget` and `Impl::buttonExists` name button targets. `Impl::pressButton` presses them through the Session's own setters, and `Impl::applyValue` sets a control from either kind of mapping. The existence checks read the engine rather than the snapshot, which asks them of every mapping. The UI's `MapOverlay` serves both modes, and `LauncherGrid::mapAreas` adds the Session View's slots, scenes and stop buttons. See the [contract](research/key-map-contract.md).

## Computer MIDI keyboard

Auto-Arm lives in `Session::autoArmTrack`, which the UI calls from `selectTrack`. `Impl::autoArmed` and `autoInput` record the armed track and whether its input was given, and `releaseAutoArm` undoes both without undo history. `setTrackArmed` and `setTrackInput` end it. `Session::Impl::ensureComputerKeyboard` makes or finds the engine virtual MIDI input named Computer Keyboard when the Session starts, with no source devices. `playComputerKeyboard` delivers a message to it and to the All MIDI Ins aggregate, stamped with the current stream time, on the message thread. The UI owns the key layout (`ComputerKeyboard`, header-only), and finds releases from `keyStateChanged` and the window timer. See the [contract](research/computer-keyboard-contract.md).

## Parameter identity

`Session::Impl::externalParameterId` gives a hosted parameter's own ID for its `device:` key. MIDI mappings of hosted parameters save it as `parameterID`. `mappingCurrent` hides a mapping whose index no longer names that ID, and `reconcileMidiMappings` moves it to the ID's new index after loading and from the remote-watch timer. Configured parameters are a `HALFTRACKCONFIGURE` child of the plug-in's state, holding parameter IDs. `Impl::transaction` ends a controller's gesture (`remoteGesture`) unless the edit comes from that controller (`applyingRemote`). See the [contract](research/parameter-identity-contract.md).

## Linked tracks

A link is a `halftrackLink` property shared by tracks, set and cleared with undo by `linkTracks` and `unlinkTracks`. A link left with one track is cleared, and the snapshot reports a link only when two or more tracks share it. `Session::Impl::linkedTracks` and `linkedClips` find the counterparts, and each edit function validates and applies them inside its own transaction, so a linked edit is one undo step. Time-selection functions widen their track list with `withLinkedTracks`. Comping goes through `Impl::compLane`. See the [contract](research/linked-tracks-contract.md).

## Input configuration

`audioInputGroups`, `setAudioInputPairStereo` and `setAudioInputEnabled` change the engine's wave input device descriptions (channel counts and enablement), flush the device manager's pending updates and refresh the Session's inputs. The engine keeps the layout with its device settings. See the [contract](research/input-config-contract.md).

## Device restarts

`DeviceStopWatch` notes, when the device stops on the message thread, whether playback was running without a take. When the device starts again, `DeviceRestart` checks every 20 ms for up to a second and calls `TransportControl::play` once the engine's timer has stopped the transport, until the play head runs. `Session::stop` cancels it.

## Track input facade

`inputSources (trackId)` and `setTrackInputTrack (trackId, sourceId)` route another track's output into an audio track through the source's native track wave input device (`AudioTrack::getWaveInputDevice()`). Assigning one enables the device, creates its `INPUTDEVICE` state through `EditInputDevices` (which adds the instance to the playback context) and targets the destination as one undo step. `Impl::input` now includes track devices, so arming, monitoring and recording treat them like hardware inputs; `Impl::feeds` follows track outputs and track inputs to refuse loops for both Audio To and Audio From. The tap is a `halftrackInputTap` property on the input destination: Pre FX (after any instrument), Post FX (before the volume plug-in) or Post Mixer (after the plug-ins and mute). `cmake/PatchRenderTrackInputs.cmake` adds the two earlier taps and makes renders carry monitored track inputs from the edit's input state. See the [Audio From contract](research/audio-from-contract.md).

Resampling is an engine wave input named `Session::resamplingInputName` that `cmake/PatchResampling.cmake` adds to the device manager and feeds from the default output after each block renders; `WaveInputDevice::resampling` marks it, so `inputNames`, Input Config and its setters leave it out while `setTrackInput` accepts it. The patch's `TrackMuteState` silences a track whose Resampling input is armed or monitoring. Arm and disarm changes invalidate that graph state on the message thread, even with monitoring Off.

## CLAP adapter decision

CLAP remains unimplemented. The [pinned-source investigation](research/clap-hosting-path.md) found that the suggested JUCE extension library creates plug-ins but does not host them. The planned native-format adapter must register with both the parent engine manager and the separate scanner-child manager; parent-only registration silently misses child discovery. Preserve full module/descriptor identity and use the existing external-processor path. No dependency or advertised capability is added by this decision. Lifecycle, real-time communication, state, native editor, event timing and latency acceptance requirements are documented in the report before implementation.


## Analysis evidence verification

`scripts/verify_decompile_coverage.py` is separate from the application and never opens the analysis project or executes a target. It accepts the full declared-start inventory and ordered coverage/selection pairs. Each run must match its exact immutable selection hash, recorded program hash and architecture; its database address order must match that selection, which must be a subset of the full inventory. Each read-only transaction freezes indexed rows and closes before file hashing, allowing the coordinator to continue without holding a reader throughout the audit. A hash of the frozen rows identifies each snapshot; unindexed batches remain explicitly excluded.

Every completed file is checked for a canonical name, regular nonsymlink path, nonzero size and recorded SHA-256, including duplicate successes across runs. Combined coverage counts each declared address once: any verified completion wins; otherwise the last attempted outcome in the supplied run order applies. Unattempted later selections do not erase earlier evidence. Per-run counts and identities remain available, so a later failure cannot hide behind aggregate success. Reports are create-only local artifacts. This establishes indexed extraction integrity, not valid semantic boundaries, recovered original source or measured product equivalence.

Instruction-model experiments also remain outside the application. Each analysis pass records the exact compiled language-model hash; concurrently running passes use distinct tool copies. A modified model must pass independent synthetic register/memory fixtures before its recovery outputs enter a combined integrity audit. Original native processor fixtures execute only their own generated instructions. Copied-project fingerprints and pre/post input hashes preserve the original evidence. The [residual-recovery report](research/residual-extraction-recovery.md) states the tested instruction forms and limits; a successful output is never treated as a compiled Halftrack feature or a semantic-equivalence proof.

Analysis output limits and rewrite options are recorded per run, separately from instruction models and application behavior. The latest isolated exporter can omit the unused syntax-tree response and allow up to 256 MiB while retaining C output; its local runner explicitly permits a 300-second function bound and 330-second process deadline. One diagnosed invalid type-size case disables only the optional `concatleftshift` rewrite, preserving its underlying operations. All original failures remain indexed. The aggregate verifier accepts differing recorded exporter fingerprints but still enforces exact target identity, inventory coverage and every completed output hash. None of these tool options enter the audio application or establish DSP equivalence.

## Channel utility interface

`Session::UtilitySettings` is the value packet for an insertable owned stereo device. `addUtility(trackIndex)` creates it before send taps/mixer; `setUtilitySettings(pluginId, settings)` validates the whole packet before one engine undo transaction. `PluginInfo` carries its kind and current settings. Native controls consume this facade using persistent device IDs. The plugin stores properties in its existing engine tree; invalid owned-device state must fail before project replacement. The audio processor receives parameter packets only through its fixed SPSC FIFO. Offline export drains playback before refreshing the FIFO; model/UI work stays on the message thread.

`movePlugin(trackIndex, pluginIndex, destinationIndex)` reorders visible insert effects through the engine's existing undo manager. Instrument, return input, send taps and mixer nodes retain their roles. The utility appears in the same device list as hosted effects and uses the native plugin-window lifecycle; its editor resolves a persistent plugin ID after undo and disables itself when the device disappears.

The allocation-free stereo processor uses original mid/side algebra, a unity-center constant-power balance law, a third-order Butterworth crossover for bass mono, and a two-pole DC blocker. Coefficients and ramp state are fixed storage. Input selection and polarity feed unweighted mid/side filter history; changing width or switching to mono therefore cannot expose an old filtered side tail after the five-millisecond weight ramp. DC precedes the final mute ramp. UtilityFilters implements the crossover and DC blocker as single-precision integrators. The DC section rounds each product separately. The crossover fuses its state updates and uses the same prewarp as the DC section. Switching from bypass to an active filter clears its history. Bass audition returns the low band in stereo, or centered when Bass mono is on. Selecting a single source channel bypasses the crossover. Four 48 kHz stereo step exports supply the filter regression fingerprints. Changing gain and width together with a running filter still needs paired measurement. See [the device contract](research/channel-utility-contract.md).

## Native effects interface

`Session::EffectKind` identifies each built-in audio effect. `addNativeEffect(track, kind)` inserts before sends/mixer, after instrument/return input and existing inserts. `setNativeEffectSettings(stablePluginId, packet)` validates all values and rejects kind changes before an undo transaction. Snapshots expose `isNativeEffect` and `effect`; UI controls use this facade. The fixed 64-value packet is indexed by `effectParameters(kind)`, whose immutable metadata supplies named XML keys, bounds, labels and default values. Unused values must be zero. This shared packet serves every implemented native device; it is not a third-party plugin format.

`NativeEffectPlugin` registers one engine type with an immutable serialized kind. The editor and saved model use named properties; audio consumes complete packets through `EffectParameterQueue`, never the model tree. Buffers allocate in preparation and reset in place. Delay/reverb declare tails, and export explicitly refreshes their queues only after draining playback. Automatic tail estimates are conservative maxima; explicit export tail duration remains the user's choice. Native editor lifecycle follows stable device identity. DSP algorithms, defaults, known gaps and independent oracles are documented in [the effects contract](research/native-effects-contract.md).

Seventeen kinds are implemented. Kinds 7–16 append Saturator, Overdrive, Auto Filter, Auto Pan, Chorus, Phaser, Flanger, Three-band EQ, Bus Compressor and Frequency Shifter without renumbering saved kinds; `Session::deviceKindCount` bounds validation and menus. Their per-sample processors live in `src/EffectProcessors.*` and are called from `NativeEffectDSP`; they allocate only in preparation. `effectCategory(kind)` groups the device menu. Modulation devices (Auto Filter, Auto Pan, Chorus, Phaser, Flanger and the shifter oscillator) lock their phase to `seconds × rate` at each block start while the transport plays or renders, so pre-roll processing cannot shift an exported LFO; when stopped they free-run. Tracks accept up to 64 engine plugins (instrument, inserts, sends, mixer and meter); insertion beyond the limit fails explicitly without an undo entry.

Tempo-synced delay extends `EffectSettings` with derived `tempoBpm`; device serialization still stores only named control values. The message-thread timer publishes project-tempo changes at 30 Hz. `setNativeEffectSettings` compares actual control values, so stale derived tempo cannot create an edit or override the transport. Export refreshes the derived tempo before graph rendering. Eleven rhythmic ratios fit a preallocated 12-second delay at the supported minimum of 20 BPM. This is bounded parameter synchronization, not sample-accurate tempo-map automation.

## MIDI effects

Native effect kinds 17–23 (Arpeggiator, Chord, Scale, Pitch, Velocity, Random, Note Length) are MIDI-only `NativeEffectPlugin` instances: no audio buses, `takesMidiInput()`, inserted immediately before a MIDI track's instrument. `effectIsMidi(kind)` identifies them; `addNativeEffect` rejects them on audio/return tracks and `movePlugin` keeps MIDI effects ahead of the instrument and audio devices after it. The owned `midifx::Processor` (`src/MidiEffects.*`) holds fixed-size note/arpeggiator/pending-release state and is called from `NativeEffectPlugin::processMidi` with block-relative note events; the plugin rebuilds the engine MIDI buffer in time order with retained non-note events. Releases always use the pitches chosen at note-on. The arpeggiator follows the project beat grid while playing or rendering and a free sample clock when stopped. The [MIDI effects contract](research/midi-effects-contract.md) records rules, gaps and evidence.

## Native instruments

Native effect kinds 24–27 (Poly Synth, FM Synth, Drum Kit, Wavetable) are instrument `NativeEffectPlugin` instances (`isSynth()`, MIDI in, stereo out). `Session::setTrackInstrument(trackId, kind)` replaces a MIDI track's sound source in one undo transaction; `std::nullopt` restores the built-in Halftrack Synth, and choosing the current instrument is a no-op. The replacement keeps the old position, so MIDI effects stay ahead and audio devices after it. `TrackInfo::instrument` reports a native instrument separately from `plugins`; `addNativeEffect` rejects instrument kinds, and `showInstrumentEditor(trackIndex)` opens the generic editor (an eight-column layout for large devices). The shared packet now has 64 values. DSP lives in `src/Instruments.*`; see the [instruments contract](research/instruments-contract.md).

## Sampler instrument

`EffectKind::sampler` (kind 28) is a native instrument that plays one decoded sample. `setInstrumentSample(trackId, file)` validates the file and sets the plugin's `halftrackSample` property (an absolute path in the live edit) inside one undo transaction, replacing a non-Sampler instrument through the shared `replaceInstrument` helper. The plugin decodes on the message thread and publishes an immutable `instruments::SampleData` through an atomic pointer. The audio thread acknowledges each pointer it adopts, and older data is freed only after that acknowledgement. Save collects samples into the Assets folder with clip media and writes project-relative paths; `relocateSample` then follows the copy without decoding or history. `NativeEffectPlugin::resolveSamples` makes saved paths absolute before the candidate edit is built and rejects missing or unreadable samples. `PluginInfo::sample` reports the file; the instrument panel's `SampleView` shows it. The Drum Sampler (kind 29) generalizes this to 16 sample slots (`sampleSlotCount`/`sampleSlotProperty`), each with its own published and acknowledged pointer, and `setDrumPadSample` loads or clears a pad. Its 81 controls led to the 128-value settings packet. The instrument panel's `DrumPanel` shows the pads. See the [sampler contract](research/sampler-contract.md).

## Racks

Native kinds 30–33 are racks: `instrumentRack`, `audioEffectRack`, `midiEffectRack` and `drumRack`. Devices added later follow them: Channel EQ (34), the Tuner (35), the Spectrum (36), Pedal (37), Beat Repeat (38), Filter Delay (39), Erosion (40), Resonators (41), Vinyl Distortion (42), CC Control (43, a MIDI effect), Align Delay (44), Dynamic Tube (45), Note Echo (46, a MIDI effect) and the MIDI Monitor (47, a MIDI effect without controls). `deviceKindCount` (48) bounds persisted kinds, and code that lists devices skips racks with `Session::isRackKind`. Instrument and Drum Racks take an instrument's place through `setTrackInstrument`, a MIDI Effect Rack sits with the MIDI effects and an Audio Effect Rack with the audio devices. The MIDI Monitor leaves its MIDI buffer untouched; the audio thread packs each message into a fixed ring of atomics and records held velocities, and `Session::midiMonitor` copies them on the message thread, rejecting a copy the writer overtook. A rack's `EffectSettings` hold its 16 macros (0–127) and, at `rackChainSelector`, its chain selector, so `setNativeEffectSettings` and `setDeviceAutomation` set and automate them like any control.

The model is the rack plugin's own engine tree (`src/Racks.h` names the identifiers): `RACKCHAIN` children hold `RackChainSettings` (name, volume, pan, activator, solo, key/velocity/select zones, and for Drum Rack pads the receive note, play note, choke group and sends) and, inside each chain, the chain's device `PLUGIN`s (native devices and the channel Utility); a Drum Rack's `RACKRETURN` children are return chains; `MACROMAPPING` children map a macro to a device control, a chain's volume, pan or send, or the chain selector, between a minimum and maximum; `MACROVARIATION` children store named states of the 16 macros, and two 16-bit masks on the rack exclude macros from variations and from Rand. The engine ignores variations; launching one or Rand writes the macros through `setNativeEffectSettings`. Rack, chain and device IDs are engine item IDs, remapped when a track or chain is copied. `PluginInfo` reports `isRack`, `chains`, `returns` (`RackChainInfo` with nested `PluginInfo` devices), `mappings`, `variations`, the two exclusion arrays, `visibleMacros` and `macroNames`; `racks::locate` finds any device or chain in a snapshot.

Commands, each one validated undo step: `addRackChain`, `removeRackChain`, `moveRackChain`, `duplicateRackChain`, `setRackChainSettings`; `addRackDevice`, `addRackUtility`, `removeRackDevice`, `moveRackDevice`, `setRackDeviceEnabled`, `setRackDeviceSample`, `showDeviceEditor`; `setRackMacroMapping`, `removeRackMacroMapping`, `setRackVisibleMacros`, `setRackMacroName`; `setDrumRackPadSample`, `swapDrumRackPads`, `addRackReturn`, `removeRackReturn`; `groupDevices`, `groupInstrument` and `ungroupRack`. Devices inside racks use the ordinary `setNativeEffectSettings`, `setUtilitySettings` and `setDeviceAutomation`. Chains keep MIDI effects, one instrument, then audio devices, and racks nest four deep. `racks::validateRack` checks the whole subtree (limits, IDs, properties, device order and mapping targets) when a project loads, before the open project is replaced.

`RackEngine` (`src/Racks.*`) runs inside the rack's `NativeEffectPlugin`. On the message thread a tree change re-creates and initialises inner plugins and builds an immutable `Layout` (chains, devices, zones, mappings, compensation delays), published through an atomic pointer; the audio thread acknowledges each layout it adopts and older ones are freed only after that. `process` works through the block in preallocated chunks: it routes each chain its share of the MIDI with sample offsets (key and velocity zones, Drum Rack receive/play notes and chokes), runs each chain's devices with a chunk context, applies 5 ms gain ramps for the chain selector, volume, pan, activator and solo, and sums chains and Drum Rack sends into fixed buffers. Shorter chains are delayed to the longest chain's latency, and the chain mix by the returns' latency. Macro values reach mapped controls through `NativeEffectPlugin::setRackControls`, a fixed array, at block rate. The realtime source guard covers `RackEngine::process` and the choke path, and `tests/RackTests.cpp` audits allocation in the rack callback. The device view's `makeRackEditor` (`src/RackEditor.*`) shows macros, chains or the Drum Rack pad grid, the zone editor or pad controls, and the chain's devices. See the [rack contract](research/racks-contract.md).

## MIDI transformations

`transformMidiNotes(clipId, noteIds, operation, gridBeats)` operates on stable note IDs in arrangement or Session clips. It resolves the whole selection and computes proposed note values before calling the existing `updateMidiNotes` batch validator. One native undo transaction changes the complete group; invalid IDs, bounds, grids, or a too-large stretch preserve notes and history. Empty API selection is a no-op. The piano-roll Note tools menu and Cmd/Ctrl+U deliberately select all clip notes when the UI selection is empty. Cmd/Ctrl+Shift+U quantizes endings.

Starts quantize to the nearest grid with ties later; duration stays unchanged and the result is constrained to the clip. End quantization preserves starts and the model's 1/960-beat minimum. Reverse reflects complete note intervals inside the selected time extent. Pitch inversion reflects around the selected lowest/highest pitches. Legato extends each note to the next distinct selected onset, or the selected end for the last chord. Half/double time scales starts and durations around the earliest selected onset. Fixed length uses the editor's chosen note length, bounded by the clip end. IDs and velocity remain unchanged. These are documented deterministic defaults, not measured numerical reference parity.

## Group tracks

Groups are engine submix folder tracks with Halftrack's constant-power mixer. `Snapshot::groups` and `TrackInfo::groupId` report them without changing track indices; `groupTracks`, `ungroupTracks`, `moveTracks` and the group mixer commands are documented in the [groups contract](research/groups-contract.md). `moveTracks` reorders the engine's tracks with `Edit::moveTrack` at a `TrackInsertPoint` (parent folder and preceding sibling); both views' header drags place drops with one rule taken from the reference's drop target (`dropBeside`), the Arrangement from its lanes and nesting strips (`trackDropAt`), the Session view from its column titles (`columnDropAt`), and draw the place over the headers. `GroupInfo::position` places each group's header among `Snapshot::tracks`; the views, the stem export and the export window list groups and tracks from it in display order (`visualOrder`), so empty groups have a place. `removeTracks` deletes tracks and groups, a group with its subtree, after the per-track clean-up `removeTrack` did; `Impl::deletable` holds the reference's enable rule, which `canRemoveTracks` reports. Sends come from `sendSources()`, the non-return tracks and the groups: `findSend`, `createSend`, `setSendGain` and the routing refresh take any `te::Track`, and a group's AuxSend sits in its own plug-in list around its `halftrack-mixer`. Mixer keys resolve tracks and groups through `mixerSource`. The Arrangement presents a group to its automation code as a track (`automationView`), so the targets, envelopes and writes for tracks serve groups; Automation Mode's choosers are one `AutomationChoosers` in track and group headers. Group gain and pan record the same undoable manual-level properties as track faders, and the post-undo parameter refresh includes group mixers. `launchGroupSlot(groupId, scene)` queues every member on the global grid like a scene restricted to the group, and `stopGroup` stops the members. The Session grid builds display columns (a group column before its members; folded members hidden) for painting, hit testing, mixer strips and scrolling. The Session mixer shows a column-layout `GroupHeader` for each group.

## Audio-device changes during takes

Every audio-device stop is followed by a device-list rebuild in the pinned engine (`prepareToStart` on restart, and the wave-device rebuild on a layout change). That rebuild stops all input recordings with `discardRecordings = true`. Before the fix, an input-channel change through the `AudioDeviceManager` (the call Audio Settings makes) or a driver restart lost both Arrangement and Session takes. The transport stopped, and slot takes stayed marked as recording. `Impl::DeviceStopWatch` is a second `AudioIODeviceCallback` on the device manager. Its `audioDeviceStopped` calls `Session::stop()` synchronously when a take is active and the stop arrives on the message thread, so takes are kept before the restart schedules the rebuild. A stop on another thread is forwarded through an `AsyncUpdater`, posted before a later restart can schedule the rebuild; that path is untested. Its IO callback only clears the outputs that the device manager adds to the engine's, and it is a root of the realtime source guard. The watch detaches before the session closes, so removing it does not end a take. No dependency patch is involved. See [open questions](open-questions.md#audio-device-changes-during-takes).

The engine's device manager would silence a callback once its load meter passed 0.98, and skip that callback's input and stream time with it. `Session::Impl` raises the limit above the meter's maximum of 1, so the engine renders every callback at any load and every input block the driver delivers reaches the take. `tests/RecordingStallTests.cpp` drives the meter past 0.98 with stalls injected by a test-only device-manager callback. See [open questions](open-questions.md#cpu-overloads-during-takes).

## Session recording

`recordSlot(track, scene)` targets the armed track's input at an empty slot (a non-undoable destination), applies it to the graph synchronously and starts an engine punch-in at the next launch boundary's unlooped time. `Impl::slotRecordings` tracks active takes. Ending one (pressing the slot, another slot, a track or global stop, or transport stop) calls the engine's async or immediate `stopRecording`. A single completion step removes the slot destination, makes the take loop over its recorded beats, assigns MIDI note identities or audio tempo metadata, and queues playback at the past stop boundary for in-phase continuation. `SlotInfo::recording` reports active takes; armed empty slots draw a record button. See the [Session recording contract](research/session-recording-contract.md).

Takes leave the transport out of recording, so `Impl::anyRecording()` (Arrangement recording or a non-empty `slotRecordings`) guards the edits a take cannot survive. These are undo and redo, audio and stem export, freeze and flatten, and input assignment. Rendering frees the playback context and with it every input recording. Undo can reach the recording track's arm or input. Flattening removes a MIDI track's input. `removeTrack`, `removeScene`, `addMidiClipToSlot` and `importAudioToSlot` refuse only for a recording track, scene row or slot: deleting the slot would lose the take, and a finished take replaces its slot's clip. Other track, scene and slot edits, MIDI import and save keep the take. `newProject` ends takes through `stop()` before replacing the edit, as `loadProject` does. `seek` (and locator navigation, which uses it) calls `stop()` while `anyRecording()` holds, before it moves the play head the take is timed by. `setTrackArmed` refuses to disarm a track whose take records, because the take records through its slot's own armed destination and would continue on a track that reports itself unarmed. The other edits refused only during Arrangement recording keep the take: monitoring and instrument changes on the recording track, Arrangement clip and time edits, track, device and mixer automation, follow actions, count-in and recording quantization. See [edits during Session takes](open-questions.md#edits-during-session-takes).

## Session mixer layout

`LauncherGrid::masterX()` places the Master column after the last display column, clamped to the right edge when tracks scroll; scene hit testing, Stop All and the master strip use it. `mixerHeight()` grows the mixer by 40 px per three returns. Column-layout `TrackRow`s build one rotary send knob per return from `TrackInfo::sends` and call `setTrackSendGain`. The `MasterStrip` edits `setMasterGain` and shows the master peaks, disabled while master volume has automation.

## Integer export precision

The full-project and selected-range renderers use `PcmExportFormat` with WAV, AIFF and FLAC encoders. The integer writer quantizes the floating mix directly at the measured output precision, adds a signed half step in single precision, truncates and respects the signed limits. JUCE retains responsibility for container metadata and byte packing. Resampling, normalization and channel reduction precede the optional rectangular or triangular dither and final sample conversion. The process seeds each active integer writer once. Its sequence advances in stereo frame order and survives buffer boundaries. A 32-bit floating-point WAV bypasses both dither and integer conversion. [Measurement and scope](research/paired-mixer-render.md)

## Crossfader

Tracks carry an undoable `halftrackCrossfade` side (0 none, 1 A, 2 B) and the edit an undoable `halftrackCrossfader` position (-1 to +1); both are validated on load, as is the edit's undoable `halftrackCrossfadeCurve` (0 to 6, Constant Power when absent). `Session::crossfadeGain` reads the reference's seven curves from tables sampled as it samples them ([crossfader contract](research/crossfader-contract.md)). `Impl::refreshCrossfade` runs on every model change, project preparation and parameter refresh after undo, and stores each `TrackMixer`'s gain, or for Transition its fader-position factor, in atomics. The mixer tests the combined crossfade and volume gain against the silence threshold. Its existing per-block side-gain ramp scales each panning coefficient before that coefficient touches an audio sample. The Session mixer shows A/B buttons per strip and a crossfader on the master strip.

## Stem export

`exportStems(folder, settings, files, overwrite)` plans "<project> <name>" files for every top-level track, group (before its members), return and Master, checks none exist unless replacing is confirmed, then renders each through the ordinary `exportAudio` path. Before each stem it restores the project's solo and mute properties outside history. For tracks and groups it then solos the target and mutes other returns (dry stems); for a return it solos only that return (fed by its sends); Master uses the project's own state. Afterwards it restores every property, removing absent ones, and the saved flag. `AudioExportSettings::stems` carries the export window's "All Individual Tracks" choice, which picks a folder and confirms replacement.

## Time edits

`insertTime(start, length)` and `deleteTime(start, length)` work in arrangement seconds across all audio and MIDI tracks. They first check every clip that crosses an edge. Audio clips must be splittable with `ClipTrack::splitClip` (an editable unwarped range, at least 2 ms outside the fades). MIDI clips must be plain (unlooped, unoffset, normal speed), because they are edited in place rather than split: inserting grows the clip and moves notes from the point on, deleting removes notes starting inside, truncates a note crossing the start, moves later notes and shortens the clip. Locators move or, inside deleted time, go. Every automation curve with points (track mixers, native device controls, group mixers, master) is rebuilt with points shifted or removed. Each command is one undo transaction. The Edit menu applies them to the loop range, with Cmd/Ctrl+I and Cmd/Ctrl+Shift+Delete in the Arrangement.

## Freeze and Flatten

`setTrackFrozen` writes the engine's `frozenIndividually` track property through the undo manager; the engine's listener renders the freeze (or removes it) synchronously. `Impl::unfrozen` guards device, instrument, clip and note commands on frozen tracks. `flattenTrack` converts the engine's freeze render into a WAV in Assets, unfreezes outside history (the engine cannot render during undo), then in one transaction removes instrument and device plugins and clips, clears MIDI state and inserts the audio clip. Native instruments and the built-in synth report `producesAudioWhenNoAudioInput` so the engine's audio-node check accepts MIDI-only freezes. A `FreezeRender` scope spans each edit that can render a freeze: `setTrackFrozen`, and `redo` of the "Freeze track" step. During the render it points Sends Only tracks at Master outside history, because the render graph leaves their own output out of the mix, then restores them. Afterwards it has the engine's file manager validate each new freeze file, so the cache reopens a file it failed to open before the render wrote it. `bounceTracksInPlace` and `bounceToNewTracks` render through the same freeze, made outside history when a track has none, and read the render back from the engine's freeze file. Bounce to New Track then unfreezes its sources outside history before its one transaction copies each source with `copyTrack` and `freshCopy` (`Impl::bounceTrackFor`), strips the copy to its mixer, and places the render's clips. Session clips, which renders never play, are rendered by `Impl::renderSessionClip`: outside history it adds a copy of the clip to the track's Arrangement after everything else and renders only that clip with the engine's renderer, with the plug-ins from the mixer on disabled as a freeze disables them and `wrapRemainder` folding a looping clip's tail onto its start. See the [freeze contract](research/freeze-contract.md).


## Track Delay

`TrackDelayPlugin` (in `src/Session.cpp`) sits after a track's devices and before its sends and mixer once a delay is set. Positive delays run through a ring buffer allocated in `initialise`; negative delays are reported as latency, and the engine's delay compensation moves the track earlier. It keeps the delay in milliseconds or, with `halftrackDelayInSamples`, in whole samples (`halftrackDelaySamples`), reading the unit and value through atomics on the audio thread. Device insertion keeps new devices ahead of it. See the [track delay contract](research/track-delay-contract.md).

## MIDI controller lanes

`setMidiControllerLane` maps Halftrack lanes onto the engine's MIDI controller events in the clip's sequence (CC values stored as 14-bit, pitch bend offset by 8192) and replaces a lane in one transaction. `describeClip` groups them back into `ClipInfo::controllers`. Insert and Delete Time carry them with notes. The piano roll's `LaneView` edits velocities through `updateMidiNotes` and lanes through `setMidiControllerLane`, previewing locally until release. See the [controller lane contract](research/midi-controllers-contract.md).

## Arrangement time selection

The Arrangement canvas paints its grid from the same tempo map, meter markers, viewport and editing grid used for hit testing. The painter accepts a local rectangle. Its bands continue through the track drop area, returns and Main. Selected track rectangles use the brighter palette while clip, envelope and time-selection overlays retain their editing regions. [Timeline grid measurements](research/edit-grid-contract.md#arrangement-timeline-body)

`Impl::timeSelection` holds the selected range and track IDs; the canvas sets it from drags over empty lane space and draws it over the selected lanes. `splitRange`, `deleteRange` and `duplicateRange` validate every edge with `splittableAt`, then cut tracks with `splitTrackAt`, which uses the engine's split for audio and `splitMidiClipAt` for MIDI so both halves keep zero offset. See the [selection contract](research/arrangement-selection-contract.md).

## Time signature

The meters are the engine tempo sequence's `TimeSigSetting`s, one per time signature marker, kept in beat order in its state; the marker commands edit them in one transaction each and `validateProjectTempo` checks the order and meters. The engine behaviour reports that a beat does not depend on the meter, so every Halftrack beat stays a quarter note, and `cmake/PatchMeterBars.cmake` makes the engine's bars numerator × 4 / denominator beats, each marker starting one. `Session::barAt` and `barStart` count the same bars from `Snapshot::timeSignatures` without the engine. The UI still derives bar lengths from `Snapshot::timeSignature`, the meter at the playhead. See the [time signature contract](research/time-signature-contract.md).

## MIDI note tools

`src/NoteTools.*` holds each tool's field table and a pure `notetools::run` from notes to notes. `notetools::range` and `limited` give the ranges that narrow with other values. Rhythm, Shape, Stacks and Time Warp also take a `Session::NoteToolContext` (time range, clip scale, Drum Rack keys) from `Session::noteToolContext`. They use `notetools::ReferenceRandom`, a portable copy of libc++'s minstd and distributions. `src/NoteTools.cpp` is built without floating-point contraction, so only its explicit `std::fma` calls fuse.

`Session::applyNoteTool` validates the settings and every resulting note in one transaction:

- Quantize and Time Warp move the chosen notes in place.
- The other tools remove the chosen notes (and, for Rhythm, its key's notes starting in the range) and add the result.

The piano roll's `NoteToolPanel` edits a tool's settings, with Shape's contour, Stacks' chords and Time Warp's breakpoints, and applies it to the selection. See the [note tool contract](research/midi-tools-contract.md).

## Clip scales

A MIDI clip's scale is three properties on its state, read by `clipScale` into `ClipInfo::scale` and written by `setClipScale`. `Session::scaleIntervals`, `inScale` and `fitToScale` are pure helpers shared by the piano roll's row highlighting and the Fit to Scale note tool. See the [scale contract](research/scales-contract.md).

## Groove pool

The pool is a Halftrack child of the Edit (`HALFTRACKGROOVEPOOL`), and a MIDI clip names its groove in `halftrackGroove`. `src/Grooves.*` holds the pure model:

- `grooves::Pattern` places a note's start and velocity;
- `extract` builds a groove from notes;
- `library` generates Halftrack's grooves;
- `Session::readGrooveFile` reads `.agr` files.

Playback never changes a clip's notes. The engine behaviour's `createPlaybackMidiSequence` override places a copy of the clip's MIDI list while the graph is built on the message thread. A `GrooveWatcher` on the current Edit restarts playback when groove state changes, since the engine does not watch it. `commitClipGroove` writes the same placement into the notes. In the UI:

- `GrooveBox` sits beside the note editor;
- the Groove Pool window is `GroovePoolPanel`;
- the browser has a Grooves category.

See the [groove contract](research/grooves-contract.md).

## Crash recovery

`Session::writeRecovery` serialises the live edit (absolute media, `halftrackRecoveryOf` naming the saved project) without touching the project file or history, and `recoverProject` reuses `loadProject`'s validation before detaching the result from any file. `MainComponent::Impl` owns the 30-second autosave tick, the startup prompt and removing the copy once work is saved or discarded; `Main.cpp` chooses the application-data location. See the [recovery contract](research/recovery-contract.md).

## Device presets and default set

Live Clips (`saveLiveClip`, `readLiveClip`, `loadLiveClip`, `loadLiveClipToSlot`) write a `HALFTRACKCLIP` XML file: the clip's state (its sample's `source` replaced by a relative `sample` attribute) and the track's device state from `Impl::deviceTrackState`, which Save as Default Track shares. Loading remaps the saved track and the clip together with `EditItemID::remapIDs`, so the clip's curve modifiers keep naming the copied devices; it then makes a track from the state (as `addFromDefault` does), inserts the devices into an empty track's chain, or retargets the mixer's envelopes to the track's own mixer, before inserting the clip with `insertClipCopy`. The new-track Session destination accepts the row immediately following the last scene. It appends that scene through the ordinary scene command inside the track-and-clip transaction. Audio assets are collected before any project edit and retained across Undo for Redo. See the [Live Clips contract](research/live-clips-contract.md).

`readProjectCandidate` holds everything opening a project checks, up to the candidate Edit; `loadProject` swaps that Edit in, and `importProjectTracks` copies the chosen tracks' flushed states from it through `insertStates`, as Paste does. `listProjectTracks` reads only the file's XML, for the browser's unfolded projects.

`saveDevicePreset`, `readDevicePreset` and `loadDevicePreset` in `src/Session.cpp` keep presets to native settings by control key (or Utility fields), validated with the same checks as live edits; loading runs inside one edit gesture. A rack preset keeps the rack device's tree without automation, checked on reading by the project loader's rack checks (`NativeEffectPlugin::validateState`, `validateRackIdentities`, `resolveSamples`); `Impl::fillRack` gives an added or hot-swapped rack the preset's chains, mappings and settings under new identities, seeding Tracktion's ID remapping with the rack's own identity so mappings to the rack follow it. `saveDefaultSet` and `newProjectFromDefaultSet` reuse the recovery writer and `loadProject`. `MainComponent::setUserLibrary` points the browser rows, Save Preset dialog and New at the library folder chosen in `Main.cpp`. See the [preset contract](research/presets-contract.md).

## Tempo automation

`setTempoMap` rebuilds the engine tempo sequence (curve 0 ramps) inside an `EditTimecodeRemapperSnapshot`, so clips, automation and the loop keep their beats, all in one transaction. `Session::beatsAt`/`secondsAt` wrap the engine conversions; the UI's grids, rulers, snapping and labels use them instead of a constant tempo. The automation editor maps a Song Tempo lane to and from the map. See the [tempo map contract](research/tempo-map-contract.md).

## Audio warping

`ClipInfo::warp` (`WarpSettings { mode, bpm }`) and `canWarp` describe whether an audio clip follows the project tempo. `setAudioClipWarp` maps to the engine's auto-tempo, Signalsmith stretch mode and loop-info beat count in one undo transaction; tempo changes then remap warped clips in beats. Session slots always follow the tempo. See the [warp contract](research/warp-contract.md) and the [stretch alignment patch](dependencies.md#tracktion-time-stretch-alignment-patch).

Warp markers are written by `setAudioClipWarpMarkers`, which replaces the list; `moveWarpMarkers` and `deleteWarpMarkers` find markers by their source seconds, apply the reference's limits and deletion rule, and write through it in one undo step. Deleting the last marker can change the clip's tempo alone, through the loop info's beat count, before the kept markers are written at it. The audio clip view keeps its marker selection as source seconds, which moves keep, and drops markers that are gone at each sync.

## Audio clip editing interface

`ClipInfo` carries `isAudio`, `audio` (gain, fade durations and curve types), source length and `canEditAudioRange` / `canEditAudioFades`. Stable clip IDs resolve both arrangement and Session clips for `setAudioClipSettings`. Values validate before the native undo transaction; explicit manual fades disable automatic crossfade. The engine owns graph updates and clip-level DSP; this does not introduce another audio thread or claim its internals meet the stricter owned-callback contract. Invalid serialized gain/fade data rejects before constructing a candidate edit.

`setAudioClipRange(id, startSeconds, lengthSeconds, offsetSeconds)` edits unwarped, unlooped, normal-speed arrangement audio non-destructively after validating source bounds and retained fades. `splitAudioClip(id, atSeconds, rightId)` and `duplicateAudioClip(id, duplicateId)` use native copy/split operations and one undo transaction; result IDs change only on success. Slot structure is rejected. Split boundaries avoid existing fades and require 2 ms each side. Duplication shares immutable source media and places the copy at the original end. No UI code mutates engine trees directly.

Native source inspection confirms the launcher graph omits the Arrangement fade node. Halftrack therefore disables and rejects manual slot fade edits; Session gain has an actual playback test. Arrangement fades and the separate reference Session edge-fade toggle are distinct workflows; that toggle remains unimplemented.

`cmake/PatchClipGain.cmake` initializes resampler gain from the clip level before the stretch-reader constructor primes its buffers. Its exact pinned input/output checks preserve dependency notices and reject unrecognized sources. The new graph-start regression prevents a saved attenuated clip from briefly starting at unity. The complete parameter, source-ownership and verification boundary is in the [audio-editing contract](research/audio-clip-editing-contract.md).

The Arrangement canvas paints the selected audio clip's native fade curves and exposes two duration handles. Gestures carry a stable clip ID, read current settings and call `setAudioClipSettings`; they never mutate audio buffers or the model tree. Disappearing clips cause the gesture update to do nothing. One native gesture groups intermediate updates. Cmd/Ctrl+E and Cmd/Ctrl+D route only selected Arrangement audio through the same split/duplicate commands, with focused text editors excluded.

## Arrangement audio clipboard

`copyAudioClip(stableId, cut)` retains a detached native state plus an independently copied temporary source file. Supported clips are unwarped, unlooped, ungrouped, normal-speed Arrangement audio with a single source and no take comp. Copy does not mark the edit dirty or modify undo. Cut validates and retains media first, then removes the clip in one native transaction; failed copies leave the prior clipboard intact. Clipboard state survives new/open project operations within the same Session object and never uses the system text clipboard. Its temporary file is deleted when replaced or the Session is destroyed. File copying currently runs on the message thread; very large sources can pause the UI.

`pasteAudioClip(stableTrackId, startSeconds, outId)` accepts ordinary audio tracks only. It first validates the destination and copies the retained source into the current project's Assets folder. `ClipCopy::withNewItemID` remaps native identities, including automation modifier identities; `insertClipCopy` preserves existing properties without applying fresh-clip defaults. One undo transaction inserts the copy without removing overlapping clips. It publishes the new ID only on success. The pasted clip never references the clipboard temporary file, so clipboard replacement, project relocation and undo-retained clips remain independent. Multi-source comping and multi-clip/time-range clipboard are not implemented.

Arrangement Cmd/Ctrl+C/X/V and context commands call this facade. Paste uses the selected audio track and playhead, selects the created clip, and preserves timeline position. An empty-space context menu captures the target track and clicked time. Text-entry focus, piano-roll notes and Session slots retain their own command contexts.

Selected Arrangement audio has direct left/right trim targets, separated visually from its fade handles. Left trim shifts start and source offset together while retaining the end. Right trim retains start and offset. Both clamp to available source audio and the greater of one millisecond or the sum of manual fade lengths. Edges snap in timeline seconds using the editing grid; Cmd (Mac) or Alt bypasses snapping. Shift+Option/Alt-body drag slips the source in the opposite direction while holding the timeline range fixed. Every drag groups native edits into one undo transaction. Gesture events resolve the persistent clip ID from a fresh Session snapshot, including ordinary body moves; replacement at the same array index cannot redirect an in-progress drag. These gestures call `setAudioClipRange` rather than implementing another playback path.

`moveAudioClip(stableClipId, stableDestinationTrackId, startSeconds)` moves an ungrouped Arrangement audio clip between ordinary audio tracks without replacing its native identity or media. It rejects slot clips, MIDI/return/frozen destinations, recording/export activity and positions whose complete clip exceeds the engine's 48-hour timeline. Parent change and time movement share one native undo transaction. Body dragging resolves current ownership on every event and selects the persistent identity after native sorting. MIDI body dragging uses the corresponding typed move method described below. Numeric audio range, clipboard paste, duplicate and ordinary clip movement also reject overflow before native setters can clamp it.

After range changes, Arrangement selection is also resolved by clip identity. Native start-time sorting can change a clip's array index during left trim; the following mouse event and keyboard command must continue to address the edited clip. The production regression trims past a neighboring clip and checks selection plus one-step undo.


## Arrangement locators

`Snapshot::locators` exposes named point locators sorted by time, each with a persistent native item ID and an absolute position in seconds. `addLocator`, `updateLocator` and `removeLocator` use the engine marker track and undo manager. A marker has a 1 ms native storage extent; its visible position is a point. Names contain 1–128 characters without line breaks or tabs, positions fit inside the 48-hour timeline, and a project supports up to 4096 locators. Empty names on Add receive a generated label. Invalid edits and identical updates leave history intact. Project loading rejects invalid positions, non-absolute markers, invalid IDs and duplicate canonical native identities before replacing the active edit.

`seekLocator` and `navigateLocator(forward)` change transport position without dirtying the project. Previous/next excludes positions within 1 ms of the current playhead and does not wrap. Tempo edits leave absolute locators fixed. Export duration derives from playable tracks, so locators beyond the last audio or MIDI clip do not extend the render.

The Arrangement ruler has a separate locator row and Add/Previous/Next controls. Click seeks; double-click edits the name and time; double-click empty locator space adds a marker. Drag uses the timeline grid (Cmd on the Mac, Alt elsewhere, bypasses snapping) and one undo gesture. The ruler owns locator keyboard focus, with Delete removing only its selected marker. Every callback resolves a stable identity, including stale drag or editor callbacks. Right-click provides creation, editing, deletion and a named jump list. Shift-drag retains loop editing. Buttons are laid out after the canvas takes its final size, preventing overlap after window resizing. These are production-handler and layout tests; physical mouse delivery remains a separate manual check.


## Non-destructive audio reversal

`ClipInfo::reversed` and `canReverse` describe native direction and the supported control scope. `setAudioClipReversed(stableId, enabled)` validates a readable single source, a complete source region, normal speed/pitch and an ordinary unfrozen Arrangement clip. It rejects recording/export activity, loops, warping, automatic pitch/tempo, comping, groups, Session slots and clip effects/ARA. An identical request leaves document state and undo untouched. The native setter mirrors source offset and direction together in one transaction while retaining placement, gain and fades. Original media is immutable; a native background job creates cached reversed playback. Save As retains original media plus native direction/offset metadata, and reopening regenerates playback as needed.

The audio editor exposes a real Reverse audio toggle. Range, slip, split and clipboard operations retain their forward-only contract until reversal is switched off. Native duplicate retains direction and the exposed source region. The Arrangement waveform uses the immutable source interval in reverse display order, including horizontal viewport clipping; it does not edit sample buffers.

`cmake/PatchReverseChannels.cmake` fixes a reproduced immediate-export/redo silence bug in the pinned engine. Before reversed playback exists, `getWaveInfo()` previously provided zero channels when sources were plain files rather than native project-manager items. Graph construction retained that empty channel layout even after background rendering completed. The exact-source patch uses original-file channel metadata during that interval; reversal preserves the channel layout. The existing engine reader still waits for generated media. No fixed sleep, extra DSP callback or new audio-thread I/O is added.


## Standard MIDI File interchange

`importMidiFile(file, startBeat, outClipIds)` reads PPQ-based type 0/1 files into detached native MIDI lists before mutating the edit. Each source-track/channel pair becomes a new MIDI track with the existing built-in synth and a beat-synchronized Arrangement clip. Channel-independent SysEx is attached once, to the first channel in its source track (channel 1 if there are no channel events). Import retains source-relative event positions, file-track duration, notes, on/off velocities, CC, program changes, pitch bend, polyphonic/channel pressure and SysEx. Notes receive persistent editable IDs. Source file tempo/meter maps do not replace project tempo/meter; events follow the current project tempo. Track names are retained; other text/meta events are not imported.

Validation rejects unsupported time/format types, unmatched note ends, overlapping same-pitch/channel notes and unsupported system messages before creating tracks. Resource bounds are 16 MiB, 100,000 events and 64 resulting tracks per import; the complete placement must fit the native 48-hour timeline and existing beat limit. All new tracks, clips, events and synths share one native undo gesture. MIDI contents are embedded in the project; there is no external MIDI file dependency after import. Parsing is bounded but synchronous on the message thread.

`exportMidiClip(stableClipId, destination)` serializes the selected Arrangement or Session clip's source events to a type 0 file at 9600 PPQ, with the clip name and current project tempo. Export uses edited note values and release velocities, omits muted notes, and retains supported controllers/SysEx on the clip channel. Source event positions are independent of timeline placement; groove, loop repetition, clip offset and tempo maps are not rendered into the file. Times round to ticks, with at least one tick per note; export rejects source extents beyond the standard 28-bit delta bound at that resolution before touching the destination. Equal-time SysEx/controller setup precedes notes. File writing uses a temporary sibling and atomic replacement, with invalid data leaving existing files and undo history intact.

File-menu actions open native choosers. Import completion selects the first new clip in the piano roll. Export captures a persistent clip ID and writes exactly the path for which the native chooser handled overwrite consent; a stale selection cannot redirect it to a replacement clip. Model/render tests and production completion-handler tests are separate from physical native chooser checks.


## Arrangement MIDI clip clipboard

`copyMidiClip(stableId, cut)`, `hasMidiClipClipboard()`, `pasteMidiClip(stableTrackId, startSeconds, outId)` and `duplicateMidiClip(stableId, outId)` operate on complete native MIDI clip trees. The supported range is an unlooped, ungrouped, single-take Arrangement clip at normal speed with zero source offset. `ClipInfo::canEditMidiClip` exposes that scope to the canvas. Cut/duplicate/paste reject recording/export activity and frozen mutation targets. Copy retains a detached tree and beat duration without changing the document; Cut removes only after retaining that tree. Each paste remaps native identities and regenerates every Halftrack note ID before insertion. A duplicate does the same without replacing the clipboard.

Paste converts the retained beat duration through the destination tempo sequence, so copying a two-beat clip from 120 BPM to 180 BPM retains two beats, rather than its former one-second duration. Notes, controller events, release velocities, SysEx and native clip settings stay embedded in the copied state. Paste retains overlapping material. Invalid destinations and bounds reject before beginning an undo transaction; output IDs publish only on success. Each successful Cut/Paste/Duplicate is one undoable musical edit, including identities that remain stable through redo and save/reopen.

The most recent successful audio or MIDI clip copy replaces the other clip type. Failed copies preserve the prior clipboard. MIDI and audio clipboard state survives project changes within the same Session; note-editor and system text clipboards remain independent. In Arrangement, Cmd/Ctrl+C/X/V/D and clip/empty-row context menus route to the typed facade for the target track. Piano-roll shortcuts remain note operations, and focused text editors retain text commands. Successful paste/duplicate selects the new clip by identity. Context deletion also resolves its originally captured identity from the current snapshot, so a changed selection or stale menu cannot delete the clip now occupying an old index.


## Arrangement MIDI movement

`moveMidiClip(stableClipId, stableDestinationTrackId, startSeconds)` reparents an ungrouped Arrangement MIDI clip onto an unfrozen MIDI track through the native engine. It preserves native clip/note identities and all embedded events; the destination track supplies the instrument, effects and mixer, while the source instrument remains on its track. Parent and position changes share one undo transaction. The current constant-tempo project preserves clip duration and source offset; tempo-map movement is not implemented. Recording/export, slot clips, audio/return/frozen targets, stale identities and complete-clip timeline overflow reject before edits. Identical requests preserve a clean document and existing undo history.

Body dragging now selects a compatible MIDI or audio destination row and resolves current ownership by clip identity on every event. Multiple row changes within one drag are one undo gesture. Wrong-type rows do not move the clip, and deletion/replacement during a gesture cannot redirect subsequent events.


## Shared track order

`moveTrack(stableTrackId, destinationIndex)` moves a top-level audio, MIDI or return track to a final zero-based position in the shared track list. It uses the native edit's track move and undo manager, flushes native structural sorting inside the transaction and retains the original track object/state. Clip/device/note/slot IDs, embedded contents, mixer controls and send destination IDs stay with the track. Returns may precede their sources; native bus identities, not visual order, define routing. Recording/export, missing identities, invalid positions and nested-group destinations reject before edits. An identical position is a document/history no-op. Nested track-group reordering is not implemented.

Track-menu Earlier/Later and Arrangement/Session header context menus call this method. Context completion captures track identity and resolves its current index, so a later selection or deletion cannot redirect the operation. All views read the same snapshot order; selection follows its persistent track ID through movement, undo and redo. Shared row synchronization moves existing controls by track identity and updates their index; it does not rebind an open rename editor or fader to a different track. Audio output tests cover dry paths and post sends into a return placed before its sources.


## Whole-track duplication

`duplicateTracks(ids, outIds)` copies unfrozen audio and MIDI tracks and groups, a group with its subtree, using the engine's native track copy. As the reference's Duplicate does, the copies go as one block right after the last top-most item's subtree, in that item's parent (`Edit::copyTrack` at a `TrackInsertPoint` after the previous copy). `duplicateTrack(stableTrackId, outId)` duplicates one track through it; `canDuplicateTracks` reports what it would refuse. Native identity remapping creates independent tracks, devices, clips and Session slots; Halftrack additionally regenerates note IDs in every copied Arrangement/Session MIDI sequence. Device state, synth settings, mixer controls, clip timing and embedded events are retained. Audio clips share immutable project media; normal Save As collects that media into the portable destination. Existing send destinations remain references to the original return buses. Each duplicate is one native undo transaction, and redo restores the same fresh identities. Group mixers get the same curve restore as track mixers.

Copies start with Arrangement ownership and no queued/running Session launch. Input assignments live outside the copied track, so the new track is unassigned, unarmed and unmonitored; the source's capture settings are retained. Recording/export, missing sources, return tracks, frozen sources and nested groups reject before copying. Return duplication needs a separate bus-allocation policy and is not part of this operation. The new ID publishes only on success.

Track-menu and header-context Duplicate actions select the created track. Context callbacks retain the original source identity across selection changes. Model tests include copied native and generated VST3 effects, arithmetic full-buffer signal expectations through shared returns, independent synth/note/device edits, portable saves, undo/redo and generated-device input/Session ownership checks.


## Global tempo consistency

The supported constant project tempo is 20–999 BPM. `setTempo` rejects nonfinite input, clamps finite programmatic requests to those bounds, and returns without changing dirty state or undo if the effective value is unchanged. The native text editor accepts only a complete finite numeric value within the range; invalid text restores the current value without changing history. Project loading validates each serialized tempo's numeric value before constructing or replacing the edit. Tempo maps remain outside the current editor workflow.

`cmake/PatchTempoRange.cmake` raises the exact pinned engine maximum to 999 and reduces its beat-synchronized clip remapping dead zone from 1 ms to 1e-12 seconds. The larger dead zone left clips off beat after small tempo changes and accumulated drift across repeated edits. The native conversion and undo paths remain in use; absolute clips/locators retain their existing behavior. Both source files are validated before either is written, repeat application is supported, and unknown sources reject without partial writes.

Generated tests check clip beat identity and seconds, independently calculated rendered note onset and duration at 20/120/300/300.01/500.5/999 BPM, 100 consecutive small edits, absolute locator placement, saved high tempos, one-step undo and malformed-project preservation. The synchronized delay suite compares full buffers at the newly supported high project tempos; standalone DSP divisions retain their existing independent impulse tests.


## MIDI controller input and recording

`inputNames(midi)` returns typed native inputs; the default argument retains the audio-input API. `setTrackInput` validates the requested name and track type before changing its route. Inputs are exclusive: assigning one to another track removes the previous target. MIDI tracks expose the same input, Off/Auto/In monitoring and arm controls in Arrangement and Session. The recorded destination is the Arrangement track; this does not capture a Session performance.

The host policy leaves newly discovered physical MIDI inputs disabled until selected, retaining previously saved enablement. Selecting All MIDI Ins explicitly enables the currently available physical inputs. A bounded native extension performs the selected enablement/rescan synchronously on the message thread before resolving its input instance, so the first selection works. Tests use `Session(false, syntheticAudioDevice)` and a unique source-free virtual input; the engine behavior excludes physical MIDI enumeration in that mode.

Monitoring Off suppresses input, Auto follows record arm, and In plays an unarmed instrument even while stopped. Arm changes write the native destination's cached value with the edit undo manager. Monitor changes retain a per-track mode in the native state, and undo/redo reapplies that mode to the assigned input. Loading resets both the actual input and stored monitor mode to Off and disarms the target. Input enablement is an application device preference, not an undoable document edit.

`record()` starts the native input capture graph. Repeated `record()` during a take is a no-op. `recordButton()`, the UI's Record button and F9, ends the take with `stopRecording()` instead, which shares `finishRecording (false)` with Stop: the same take finalization, without stopping the transport or cancelling launches. A loop take ending that way stops its inputs unlooped directly, because switching the loop off while recording makes the engine stop the transport. With `Preferences::startPlaybackWithRecord` off, `beginRecording (true)` only sets `Impl::recordWaiting`; Play, Continue and the Session launch calls start the waiting recording (`recordIfWaiting`), and Stop clears it. Stop first starts one native “Record take” transaction, inhibits timer boundaries while native insertion finishes, assigns stable IDs to new MIDI notes and flushes pending structural sorting inside that same transaction. This also fixes redo after native recording insertion. Seeking while recording uses this same finalization before locating. Input reassignment, arm/monitor changes and history operations are unavailable during capture so those commands cannot bypass take finalization. Existing continuous edit gestures end before the take transaction.

MIDI recording is unquantized by default. The engine would merge a MIDI take into a clip it overlaps; `finishRecording` turns that merging off on every MIDI input while the takes finish, so each take is a clip of its own that replaces what it records over or, with Arrangement Overdub, takes in the whole notes (under fresh identities) and controller points beneath it ([take lanes contract](research/take-lanes-contract.md)). The merging stays on while recording, so the track's clips keep playing. Notes, note-on/release velocities, CC including sustain, pitch bend, program changes, channel pressure and poly pressure retain event bytes and timing in the generated single-channel fixture. A held note closes at stop; an empty take adds no clip. `PatchMidiReleaseVelocity.cmake` repairs release-velocity loss in native sequence import using the matched note-off, preserving the existing undo manager and GPL source. Completed notes are immediately editable and survive undo/redo and save/reopen.

The current native non-MPE recording path consolidates received channels into one clip channel. Input channel filters, MPE association, record quantization controls, replacement/take-lane choices, step/retrospective capture, physical latency/hot-plug and external MIDI output remain separate work. Native MIDI graph/capture code has synchronization and dynamic storage; generated tests do not establish whole-host real-time safety. See the exact dependency patches and test scope in [dependencies](dependencies.md#tracktion-midi-recording-and-device-policy-patches).


## Metronome and count-in

`Snapshot::metronome` and `setMetronome` expose enable, first-beat accent, recording-only mode, 20–100% gain and zero/one/two-bar count-in. The current meter is 4/4. Settings are one native undo transaction; unchanged or rejected edits preserve history. Native `CLICKTRACK` state stores click controls. Because the pinned engine stores count-in in an application preference, root `halftrackCountInBars` stores the document value and reapplies it on new/load/undo/redo/record. Load validates all click fields and rejects duplicate click nodes before replacing the active edit.

The transport Click button and its adjacent settings menu call this facade. `Snapshot::countInBeatsRemaining` derives the temporary cue from the native click range, including count-ins at nonzero positions. Count-in adds the engine's half-beat preparation lead, then four/eight clicks before the requested start; it does not require the ongoing metronome toggle. Starting Record during ordinary playback clears a stale cue and records without rewinding. Count-in length cannot change during a take.

Before starting capture, Session flushes pending native destination/arm updates, then dispatches resulting graph updates. Otherwise a queued arm update can stop the new take and re-punch during pre-roll. `PatchInputRecordingState.cmake` exposes that message-thread flush; it adds no callback work. `PatchNegativeTime.cmake` fixes negative graph seconds-to-frame rounding, matching native core time conversion and preserving positive-time behavior. Both patches retain upstream GPL notices and exact source hashes.

The metronome uses the existing native click renderer and licensed dependency samples. Acceptance fixtures substitute generated impulses and compare complete callback buffers against independent beat/accent/gain arithmetic. Recording fixtures use generated audio/controller events, never physical hardware. Export omits the metronome. Cue-output routing, alternate signatures/subdivisions, custom click selection and paired reference/listening checks remain separate work.

The native wave-input first-callback guard waits until a queued transport start has reached the graph. This avoids recording one block mapped at the old playhead location and consuming the initial sample adjustment too soon. Full recorded-file tests use the native following-block input reference, shared with the MIDI timestamp fixtures; they check all frames, early count-in cancellation, later timeline starts and one-take undo. This is generated clock alignment, not physical input/output latency calibration.


## Recording quantization

`Snapshot::recordQuantisation` and `setRecordQuantisation` expose Off, quarter, eighth, eighth-triplet, sixteenth, sixteenth-triplet and thirty-second note grids. Root `halftrackRecordQuantisation` stores the bounded enum (0–6); missing values default to Off. Invalid/nonintegral values fail load before replacing the active project. The Edit menu uses the facade; settings undo once, unchanged values do nothing, and edits during capture/export are rejected.

Recording explicitly disables the native input's remembered quantizer. Stop first finishes native recording, then applies the selected grid only to captured notes that have not yet received Halftrack identities. Existing overdub note identities distinguish earlier material. Snap each new onset on the absolute project beat grid; retain duration/velocity and clamp the onset to the captured clip's available range. Note ends, controllers and other recorded events retain their timing. Copy the native note-pointer list before editing timing, since native order can change. Quantization and identity assignment share the single Record take transaction, so one undo removes the take and redo restores its editable identities. Monitoring remains immediate and unquantized.

Recording quantization currently requires ordinary unlooped, ungrouped, single-take MIDI clips with no source offset and normal speed; loop recording is rejected before capture when quantization is enabled. Raw recording and audio-only loop capture remain available. Other strengths, swing/groove, note-end quantization and quantized loop/offset recording are separate work.


## Master output level

`Snapshot::masterGainDb` and `setMasterGain` expose the native master volume, after all ordinary and return-track contributions. Its range is silence (-100 dB) through +6 dB, with new projects at unity. Finite programmatic values clamp; nonfinite values fail before changes. Compare native normalized fader positions for no-op detection, avoiding float round-trip history entries. A drag is one native undo gesture. The bottom-right vertical fader and numeric entry use this facade; double-click restores unity. Export renders the same master stage. No additional audio callback or DSP is introduced.

`Snapshot::masterPan` and `setMasterPan` address the final native stereo pan parameter. The existing master processor applies the measured left/right balance after the Main device chain, using centre unity and a channel-gain floor of 0.00001. The setter validates on the message thread and groups drag edits in the native undo history. The Session Main strip uses the measured 27 × 33 rotary control. A drag forms one undo action and double-click centres the output. An active saved pan envelope owns the parameter until bypassed. Projects without pan state start centred. The same native node runs during playback and stereo export. [Main pan measurements](research/paired-mixer-render.md#main-stereo-pan)

Native `MASTERVOLUME` state persists the level. Loading rejects duplicate groups, unexpected/multiple plug-ins and nonfinite/out-of-range normalized volume values before replacing the active edit. Missing legacy state retains the engine default. Independent generated stereo renders compare every output frame for silence, attenuation, unity and +6 dB, including a known return contribution, undo/redo and reopen. Master pan, a master effects chain and dedicated cue routing remain separate work.

Fader positions follow the reference's level scales (`src/LevelScale.h`; [contract](research/mixer-laws-contract.md)). `Session::Impl`'s constructor builds the volume and send tables and installs them in the engine through the [fader laws patch](dependencies.md#tracktion-fader-laws-patch) before any Edit exists, so every volume plug-in and aux send, on the audio thread too, reads positions through them. The public API stays in decibels. `Session::automationValueToProportion`, `automationProportionToValue` and `levelRange` use the tables directly, so they need no Session. `prepareEdit` marks every Edit with `halftrackFaderLaw` = 2. `loadProject` validates an unmarked project against the engine's own law's ranges, then `migrateFaderLaw` converts its positions to the same gains, before `restoreManualMixerState` and Edit construction. A project with any other marker value is refused.

`TrackMixer` (type `halftrack-mixer`) is a `te::VolumeAndPanPlugin` whose `applyToBuffer` replaces the engine's panning with the reference's. It mixes a stereo matrix and a split matrix, each coefficient smoothed over 15 ms, by a mode amount that ramps over 75 samples, then applies the crossfade gain. Its split pans are its own automatable parameters ("left split stereo", "right split stereo"), attached to `halftrackSplitLeft` and `halftrackSplitRight`. Its `halftrackPanMode` reaches the audio thread through an atomic, updated in `valueTreePropertyChanged` so that undo applies too. Session's mixer helpers map an `AutomationTarget` to its parameter, value property, manual property and saved parameter ID. A split pan target on a mixer without split pans (the Main's, or an older project's engine mixer) has no parameter, and its edits are refused.

Device chains: `Session::Impl::chains()` lists every track's and group's plug-in list, with its track, and the engine's master plug-in list (the Main's chain, played before the master volume plug-in). Device lookups by id (`nativeDevice`, `externalPlugin`, `utility`, `rack`, `visitDevices`) search them all, with a `te::Track*` owner that is null for the Main's. `effectChain (id)` resolves a group's or the Main's list, `devicesIn` lists a chain's user devices, and `listEnd` is where a device goes before a chain's mixer and meter. The chain-id command overloads hand a track's id to the track-index commands.

Selection linking lives in `Session::Impl::moveLinked`, called by the track volume, pan, split pan, send and activator setters after they apply their own change. It keeps the interface's selection (`setSelectedTracks`) and, per linked control, where each selected track's control stood at its first linked move; a new selection clears them. Members are moved through the same public setters, with `linkedMove` stopping recursion and `composite` keeping one undo step, so capture, override and validation apply to each. `resetTrackControl` sets `linkReset`, so every member takes the default.


The generated audio device has an optional bounded `HALFTRACK_TEST_DISPATCH_MS` stress setting, changing message-dispatch pacing without changing its 48 kHz/256-frame clock. The dedicated MIDI-monitor test runs the production routing/undo path with delayed dispatch and an idle interval, with independent assertions for redo availability, actual mode and output silence. This supplements the complete recording suite; it does not open physical devices.


When a previously monitored MIDI track loses active input through monitor mode, Auto disarming, reassignment or undo/redo, Session flushes pending input/graph updates and injects sustain-off plus All Notes Off for all sixteen channels through the native graph. Instrument release tails remain available; no processor is reset from the message thread. Only tracks crossing from active to inactive receive this release, so unrelated mixer undo does not interrupt notes. This releases that track's MIDI voices rather than claiming per-source/MPE voice isolation. Generated tests cover held/sustained notes, channels 1/16, history, assignment and completely empty tracks. The native injection path retains the dependency's existing synchronization; this does not strengthen the whole-host real-time guarantee.


## Tap tempo

`tapTempo(monotonicSeconds)` accepts message-thread clock timestamps. The first tap anchors without editing; later taps estimate tempo from the mean of the latest four accepted intervals. A pause over three seconds starts a new estimate. Intervals faster than 999 BPM are ignored without moving the anchor, while nonfinite, negative or backwards times fail. Accepted estimates stay within 20–999 BPM and use the same native tempo model and beat-synchronized clip remapping. Each changed estimate is a separate undoable tempo edit; unchanged estimates add no history. Manual tempo entry, undo/redo and successful new/load reset the transient estimator. Only the accepted tempo is serialized.

The transport Tap button supplies the monotonic clock and does not start playback. Export rejects taps before modifying estimator or project state. Deterministic timestamps test averaging, outlier bounds, debounce, history and resets; rendered notes verify the actual new beat timing. The UI test invokes the real button callback and bounds its timestamp using the surrounding clock reads. Physical rhythmic input and reference tap-estimator matching remain unverified.


## Clip activation

`ClipInfo::active` reports the inverse of the native clip mute field. `setClipActive(clipId, active)` finds a stable audio/MIDI identity across Arrangement and Session slots, rejects missing/ambiguous IDs and frozen tracks, and changes native mute in one undo transaction. Equal values are no-ops. Export rejects edits. No musical events, media, position, loop, or launch ownership are deleted. Version-1 projects retain the native `mute` field; absent means enabled and present values must be 0 or 1. Malformed loads retain the active edit and redo.

Arrangement and Session context menus expose Activate/Deactivate; unmodified **0** toggles the selected clip outside Piano Roll and text editors. Inactive clips use a desaturated fill and `OFF /` label. Deferred menus resolve their captured clip identity, including when selection changes or a slot is replaced.

The facade requests a native message-thread graph update on activation changes. Undo/redo compares surviving clip states and requests the same update only when activation changed. The exact-source activation patch invalidates prepared wave readers when mute changes, preserves the seconds-based MIDI node's source identity and atomic mute-transition state, and releases inherited active notes in the looping MIDI node. Existing release/effect tails are allowed; deactivation is not a hard downstream effect bypass. Re-enabled Session clips resume their future events without a new launch; chasing every held controller/MPE state is not established. The native buffer and graph paths keep their separately documented real-time limitations.

Generated tests compare complete offline audio/MIDI renders, undo/redo, duplicate and save/reopen, then use the actual hosted driver for timeline/Session activation while sounding. Independent instrument tracks, repeated transitions, retained launch ownership, invalid loads, export reentrancy and native UI dispatch have dedicated coverage. Physical input and sample-exact reference transition timing are separate manual/measurement work.


## Piano-roll note splitting

`splitMidiNotes(clipId, noteIds, splitBeat, insertedIds)` splits only selected notes whose interiors cross the clip-relative marker. Every identity, split duration and note-count bound is validated before changing any native state. Empty selections and exact note edges are no-ops; sub-minimum fragments, invalid IDs, frozen tracks and notes carrying expression children reject the complete request. Failure preserves the output argument and history. A successful no-op clears the returned IDs without dirtying the project.

The original note keeps its identity as the left half. A native note copy forms the right half with a fresh ID, retaining release velocity, colour, mute and additional ordinary properties. Both halves share one native undo transaction; returned right IDs follow the input selection order. Splitting intentionally creates another note onset at the marker, so envelopes can retrigger. It is not intended to preserve the unsplit waveform. Expression envelopes need a separate time-remapping implementation and are never silently discarded.

Cmd/Ctrl+E and **Note tools → Split Notes at Marker** apply to the selected notes, or all crossing notes if no note is selected. The new right halves become selected. Both Arrangement and Session piano rolls use the same command; the ruler remains clip-relative and Session marker changes do not seek Arrangement. Text input keeps its shortcuts, export guards reject mutations, and delayed menu actions cannot follow a changed clip, selection or marker. Generated tests compare the complete audio against independently drawn split notes, plus identity, native properties, one-step history, atomic rejection, project reopening and actual key/mouse handlers.


## Clip display names

`renameClip(clipId, name)` resolves a unique stable audio/MIDI clip identity in Arrangement or Session, trims surrounding whitespace and rejects blank names before changing state. Equal normalized names are no-ops. The native `name` property uses the edit UndoManager for one-step undo; MIDI events, source files, clip geometry, activation and launch ownership are retained. Editing the property directly intentionally bypasses the engine's optional source-file-renaming preference. Display names, including Unicode and XML punctuation, round-trip through the existing version-1 project format. Export rejects the operation.

Both clip context menus and Cmd/Ctrl+R outside Piano Roll/text editors open the original Halftrack rename dialog. The asynchronous confirmation captures the original clip ID; changing selection or replacing a slot cannot retarget it. Cancel makes no edit. The model tests cover all four audio/MIDI × Arrangement/Session cases, exact source bytes and path retention, native history, portable reopen, stale IDs, blank input and no-op dirty state. Production UI tests open and resolve the actual modal dialog, including selection changes, undo, cancellation and a removed target.


## Session scene duplication

`duplicateScene(stableSceneId, outId)` inserts a native scene directly after the source, with a fresh scene ID and a name ending in ` copy`. Every track, including returns, gains a corresponding empty slot; populated ordinary audio/MIDI slots then receive native clip copies. Native IDs and Halftrack note IDs are regenerated while source media, names, gain, activation, looping and musical events are retained. Copies share immutable media and Save As collects the referenced files normally. The operation uses one edit undo transaction; redo restores the same copied identities.

The existing playing/queued handles belong to the original clips and are not transferred. Copying does not launch the new scene, reassign inputs or stop the source. Missing/ambiguous scene IDs, an incomplete slot row, unsupported/frozen populated tracks, recording/export and the 256-scene ceiling reject before mutation and do not change the caller's output ID. UI Session-menu and scene-context actions capture stable identity and select/scroll to the new row on success.

Generated native-driver tests check source sound before and after copying, copied audio/MIDI playback, retained muted clips, row ordering, fresh identities, independent note edits, one-step history, portable reopening, source deletion, empty rows and ceiling rejection. The test sources are registered before any operation that can prepare audio readers, so accelerated callbacks do not depend on asynchronous disk-cache timing.


## Track heights

`Session::setTrackHeight` stores a track's Arrangement height as `halftrackHeight` on the track state, without an undo manager, as the editing grid does; `TrackInfo::height` reports it (0 for the default). The UI's `buildLanes` uses it for the track's main lane; `setTrackHeights`, `scaleTrackHeight`, `optimizeHeight` and `optimizeWidth` are the gestures' and keys' handlers.

## Editing grid

A clip's own grid (`clipGrid`, `setClipGrid`, `ClipInfo::grid`) is the same child on the clip. The UI's `GridPlace` names a grid and its view (clip, pixels per beat, visible beats, width), and every grid helper takes one. `Session::EditGrid` is stored as a `HALFTRACKGRID` child of the Edit without an undo manager, so changing it is neither an undo step nor an unsaved change. `editGrid()` validates on every read, and an invalid value reads as the default. The step computation (`gridLadder`, `gridValue`, `gridValueBeats`, `gridValueName`) is static and needs only the zoom, the view's width in beats and the meter. The UI caches the grid on refresh. It routes every Arrangement snap through `snaps (mods)`, `toGrid` and `snapSeconds`, and uses `bypassesGrid`: Cmd on the Mac, Alt elsewhere.

Convert Harmony, Melody and Drums to New MIDI Track (`Session::convertToNewMidiTrack`) read the clip's audio as slicing does and pass it, mixed to mono, with the transients warping finds, to `audiotomidi::convert` (`src/AudioToMidi.cpp`), a pure analysis tested on generated audio; the drums' Drum Rack plays sounds `audiotomidi::drumSound` generates, written to the project's media.

Automatic colours live in the engine: `Session::paletteColour` is Halftrack's palette of 70 (the interface's colour grids use it), and `Session::automaticColours` the reference's sequences. The project's colour sequence index, its two pickers' next slots and the Main's colour are Edit properties, stepped inside the inserting command's transaction so undo restores them; `Impl::newTrackColour` applies the reference's rules, `Impl::recolourNewProject` colours a new project, and `Impl::colourNewClip` gives new and recorded clips random colours when chosen. The built-in default initializes its six measured track colours and Main colour together with its saved sequence and two next slots. Ordinary new projects continue to draw colours. The draws come from one process-wide minstd generator, which tests seed with `Session::seedColourGenerator`.

The menus' view state, `mixerSections`, `arrangementMixerSections` (the Arrangement's mixer, whose returns follow `arrangementControls`), `arrangementControls`, `arrangementOverview`, `timeRulerFormat` and `sceneSettingsShown`, is kept as Edit properties outside the undo history. Unlike the grid, choosing it marks the project changed (`Impl::viewStateChanged`), a new project's too.

Standard MIDI files from the browser use `importMidiFilesToSlots` for Session. The model validates destinations, reads all source events before editing, and inserts any required scenes, a MIDI track and the resulting clips together. Undo and redo cover the entire import. The Arrangement importer retains its existing track/channel and tempo-map behavior.

## Session clip moving and copying

`moveSlotClip(fromTrack, fromScene, toTrack, toScene, copy)` moves or copies a slot's clip to a slot on a track of its kind, replacing any clip there, as one undo step.

- **Within its track.** A move swaps the two slots' places in the track's ClipSlotList. The engine names a launched clip's graph node by its slot's ID and carries its playback state across rebuilds, so a playing clip plays on unchanged.
- **Elsewhere.** Other moves and all copies insert a ClipCopy with fresh clip and note IDs. A move then removes the source.

`duplicateSlotClip` copies into the empty slot below, or inserts a scene below for the copy.

The Session clipboard (`copySlotClip`, `pasteSlotClip`) holds a clip state. For an audio clip it also holds a temporary copy of the audio, which a paste collects into the project's assets. Copying to it clears the Arrangement clip and range clipboards, and their copies clear it.

`captureAndInsertScene` uses the same slot swap: each playing clip's slot changes places with its copy's in the inserted scene, so the new scene plays on at once.

## Session scene ordering

`moveScene(stableSceneId, destinationIndex)` moves an existing scene to a zero-based final row through the engine SceneList. Every track's corresponding slot moves with it, including empty and return rows. Scene/slot/clip/note identities, contents and active launch handles remain unchanged. There is one native undo step; moving to the current row is a clean no-op. Missing/ambiguous IDs, out-of-range destinations, incomplete rows, recording and export reject before mutation.

Session-menu and scene-context Up/Down actions resolve captured identity against current rows. Selection and the open clip editor retain their stable IDs while the view scrolls to the selected scene. Generated native-driver tests move sounding and queued scenes and check actual output across the pending quantization boundary, plus every row's IDs, both move directions, undo/redo, no-ops, failed-command history and save/reopen.


## Scene tempo and time signature

`SceneInfo::tempo` and `SceneInfo::timeSignature` are optional scene properties (`halftrackSceneTempo`, `halftrackSceneNumerator`, `halftrackSceneDenominator`), set by `setSceneTempo` and `setSceneTimeSignature` as one undo step each and validated on load. `launchScene` passes the scene to `Impl::scheduleSceneChange` with its launch boundary. With no boundary the change applies at once; otherwise a 2 ms message-thread timer compares the playback context's sync point, which holds the end of the block the engine is processing, with the boundary, and applies the change as one "Launch scene" undo step once it is reached. `cancelLaunches` clears a waiting change. Tempo and meter edits stay on the message thread; the audio callback is not involved. See the [contract](research/scene-tempo-contract.md).

## Immediate MIDI input activation

Input assignment, arming, monitoring and their history now complete pending native input-state and graph updates before returning. `finishInputChange` then releases sustain/notes only for tracks that lost monitoring; unrelated voices retain their original behavior. This closes the interval in which a new controller event could reach the previous routing graph.

These commands leave a playing transport and its launched Session clips running. Assigning a disabled input enables its device, which rebuilds every playback context's device list. While clearing the old graph the engine stops the node play head but leaves the transport playing; its timer would then stop the transport. `setTrackInput` therefore rebuilds the graph synchronously and resumes the play head at the position where it stopped (`Impl::resumePlayback`). Arming and monitoring changes only rebuild the graph and do not stop the play head. Device-list rebuilds from other causes still stop the transport. This was observed for a deferred wave-device rebuild; MIDI hot-plug and audio-device changes take the same engine path but are unmeasured.

The same rebuild discards takes. Clearing a context's graph stops every input recording with `discardRecordings` set and destroys the input instances, so an active take is lost. A lost Session slot take also stayed marked as recording after it was ended, and produced no clip. Session takes record through `prepareToRecord`/`startRecording` and leave the transport out of recording, so the existing guards, which test `TransportControl::isRecording`, did not cover them. `setTrackInput` therefore also refuses while any Session take records ("Stop recording before changing inputs."), before enabling any device. The refusal also covers disconnecting or replacing the recording track's own input, which its take's stop depends on. Arming and monitoring other tracks during a take remain allowed: they rebuild only the graph, and the take keeps recording. `PatchInputTakeRescan.cmake` extends the MIDI-discovery deferral to any context input that is recording, so a MIDI device appearing during a Session take is discovered after the take ends. See [the input take rescan patch](dependencies.md#tracktion-input-take-rescan-patch). Audio-device changes during any recording remain unguarded (see [open questions](open-questions.md#input-changes-during-session-takes)).

The pinned GPL MIDI-input node also needs preparation-time initialization: a newly allocated state names its consumer before registration, while replacement graphs retain the shared state's current owner. A zero unread timestamp distinguishes the first callback from a later interrupted stream. Receipt ages occupy a preallocated 256-entry array beside the existing bounded queue. On an interrupted established stream, stale nonzero-velocity note attacks and system messages are discarded; stale channel releases and controller state are retained in FIFO order at block start. Retained old state cannot set the timing origin: the first fresh event establishes it, and later fresh events keep their relative spacing. Signed elapsed differences handle ordinary counter wrap and receipt after the callback's clock snapshot.

An accurate millisecond receipt clock is selected at construction only for non-track, non-hosted input nodes. The pinned engine's physical and ordinary virtual-input paths reach these nodes from MIDI/timer threads, with additional non-audio setup messages during graph preparation/configuration; current Halftrack source does not inject into them from an audio callback. Track-derived and hosted input types are explicitly excluded, including a track input whose source is absent. If those input types reach this generic node, its ingress remains cached; their normal dedicated nodes retain their existing paths. The generic processing callback also keeps its cached-clock path. This classification prevents a desktop-dispatch stall from making a newly arriving external key appear old. It is a guarantee for the audited current call graph, not arbitrary future users of the engine input API. No allocation, lock, I/O or clock call is added to the processing callback; the dependency's existing synchronization remains outside the owned-DSP safety claim. See [the MIDI receipt boundary](realtime-safety.md#midi-receipt-clock-boundary).

`PatchMidiInputActivation.cmake` validates both files before modifying either, accepts exact pinned pristine or previously published source, and checks exact resulting hashes. Unknown sources reject without mutation. The supported source states and final hashes are recorded in [dependencies](dependencies.md#tracktion-midi-input-activation-and-interruption-patch).

Generated regressions send a key immediately after enabling In, arming Auto and redoing arm changes, without warm-up callbacks. Deliberate 160 ms interruptions test initial activation, an old attack followed by a fresh key, and six audible release paths: note-off, velocity-zero note-on, sustain-off, controller reset, all-notes-off and all-sound-off. Direct native-node checks compare channel bytes, FIFO order, fresh spacing, system suppression and exactly-once delivery. A separate regression observes the actual cached clock remaining frozen beyond the native age window before sending a fresh key; it has an explicit bounded precondition and no output-dependent retry. The release and fresh-key defects each failed before their respective corrections. Platform CI and physical controller behavior remain separate validation; these tests do not assign a single cause to every historical intermittent Mac failure.


## MIDI note activation

`MidiNoteInfo::active` is the inverse of native per-note mute. `setMidiNotesActive(clipId, noteIds, active)` validates a complete stable-ID selection before mutating, changes only differing notes in one native transaction, and rejects duplicate/missing/ambiguous identities, frozen tracks and export. Empty or already-equal selections are no-ops. Existing geometry/velocity edits retain native activation; new batch insertion honors the snapshot flag, including piano-roll clipboard paste/duplicate. Native clip/track/scene copies and splitting retain mute in their copied state. Version-1 projects save native `NOTE m`; absent means active, and present values must be 0 or 1. Invalid loads preserve the current project/history. MIDI-file export omits inactive notes.

Piano Roll **0** and the note-tools menu toggle only selected notes: a mixed selection becomes active, while an all-active selection becomes inactive. No selection is a no-op. Inactive notes use slate fills with an `OFF /` label; selected inactive notes retain an orange outline. Text editors keep their input, and whole-clip activation outside Piano Roll remains separate.


All owned MIDI clips now use the engine's beat sequencer through `MidiClip::setUsesProxy(false)`. The seconds proxy did not reconcile removed notes during graph replacement, reproducing a stuck voice when a sounding note was deactivated. `configureMidiPlayback` runs before structural graph dispatch and after native undo/redo restores clips, including project preparation and imported/copied clips. This runtime setting does not change the project XML or MIDI source events. The existing beat sequencer carries its active-note list across graph changes and releases notes absent from the new sequence. Full timing, imported MIDI, render, history and controller regressions are required for this scheduling-policy change.


Note deactivation retains controller events and downstream instrument/effect behavior. The generated held-note comparisons use a short release with no sustain pedal; arbitrary third-party instrument sustain/MPE behavior and reference-exact transition timing are not established.


## Lossless audio export containers

`Session::exportAudio(file, ExportFormat, sampleRate, bitDepth, tailSeconds)` renders the same stereo Arrangement mix through tracks, returns and master processing into WAV, AIFF or FLAC. `exportWav` delegates to it for existing callers. WAV allows 16/24/32 bits; the pinned AIFF and FLAC writers allow 16/24. Unsupported enums/depths, nonfinite/out-of-range rates and invalid tails reject before filesystem work. The format enum controls the container independently of the destination spelling. UI defaults remain WAV, 48 kHz, 24-bit and a two-second effect tail. Switching from 32-bit WAV to AIFF/FLAC selects 24-bit and disables 32-bit.

All containers use the same render guard, cancellation, latency correction, owned-DSP preparation and temporary-file atomic replacement. They do not alter project state or undo history. Format conversion alone does not introduce normalization or dither; explicit peak normalization is described below. The save chooser uses the selected format extension; if correcting the returned filename targets a different existing file, the UI requires an explicit Replace choice for that actual destination. Cancellation preserves existing data.

Generated tests decode every frame for all seven format/depth combinations against independently calculated source × master gain, with quantization bounds at 16-bit and an exact silent tail. Resampled 24-bit AIFF/FLAC are compared against decoded WAV, alongside real container signatures, metadata, invalid-input rejection, cancellation and reentrant edit/export rejection. Native UI tests exercise supported choices and both cancellation and acceptance of a corrected-extension overwrite. Physical listening and arbitrary third-party writer/plugin behavior remain separate checks.


## Session follow actions

`FollowSettings` holds a Session clip's or scene's Follow Action as the reference's model does (static reading; see the [contract](research/follow-actions-contract.md)). `setClipFollowAction` and `setSceneFollowAction` validate it through `followactions::valid` and write a `HALFTRACKFOLLOWACTION` child, which is left out at the defaults, in one undo step. `setFollowActionsEnabled` is the transient global switch. The snapshot reports `ClipInfo::follow`, `SceneInfo::follow` and `hasClips`, `followActionsEnabled` and `followActionsInUse`.

`src/FollowActions.*` holds the pure parts, built without floating-point contraction so that only its explicit `std::fma` calls fuse, as the reference's do:
- the draws;
- the A/B choice;
- groups and targets;
- chance coupling and load normalisation;
- tick rounding and validation.

The engine's own follow actions are no longer used: loading converts their old `FOLLOWACTIONS` form (`migrateFollowActions`) and removes it, so the graph runs none of them. `Session::Impl` plans Follow Actions on the message thread:
- `followWatch` reads each track's playing launch handle. It is a timer that launches, Play and Continue start, running every 5 ms while the transport plays and every 100 ms while it is stopped. A new played-range start, or a new clip, is a start, and `planFollow` draws from the track's `FollowTrack::state` then.
- The plan's time comes from the launch moment recorded by `queueTrack` (unlinked) or from the played range and the clip's loop (linked). It is put on the target clip's own launch grid.
- A plan is queued through `queueTrack` once it is within a quarter second. `queueTrack` clears the track's plan, so a launch by hand or by a scene replaces it.
- A scene launch sets `sceneEvent`, whose start is its boundary, or for an immediate launch its first clip's played start. `runSceneEvent` draws from `sceneFollowState`. `launchSceneFollow` queues the picked scene on every track without quantization and arms the next `sceneEvent`.
- Stopping the transport drops every plan.

No owned audio callback is added: the engine's launch handles carry the queued launches.

The generated monitoring fixture now records native route enablement, instance survival, note delivery and actual output separately from the restored track model. Its observer only counts source-free test MIDI and is removed through weak references; it does not change production audio code. The existing signal assertions remain. Three pending playback-graph replacements before a fresh key are also exercised. This provides narrower CI failure evidence without treating a passing local schedule as proof of the intermittent Mac failure's cause.


## Clip launch modes

`LaunchSettings { mode, quantisation, legato }` is reported for every clip and is editable on Session clips through `setClipLaunchSettings` (undoable clip properties, validated and defaulted on load). `pressSlot`/`releaseSlot` give launch buttons press/release semantics. Trigger ignores release; Gate stops on release; Toggle stops a playing or queued clip on the next press; Repeat sets the engine launch handle's repeat loop to one grid step while held. Per-clip grids resolve to engine `LaunchQType`s through the tempo sequence; Global uses the project grid. Legato queues with `LaunchHandle::playSynced` from the track's playing clip. Held buttons are message-thread state that any launch, stop, transport cancel or project replacement clears; no timer or owned callback is added. The pinned engine is patched so a repeat loop point on a block boundary restarts that whole block. The UI's `LaunchBox` sits in the audio clip view and beside the note editor for Session clips; the launcher sends press on mouse/Enter down and release on up or focus loss.

Launch velocity is set where the Session queues a clip (`Impl::queueTrack`). It works out the launch's gain (audio, along `levelscale::clipGain`) or velocity scale (MIDI) from the press's velocity (`Impl::launchVelocity`, set by `pressSlot`, otherwise 1) and the clip's amount, and hands them to the clip's launch handle before `play`. The [launch velocity patch](dependencies.md#tracktion-launch-velocity-patch) makes the slot's node take them up as the launch starts and apply them in the audio callback.

## Export channel and peak options

`AudioExportSettings` groups the current format/rate/depth/tail options with `mono`, `normalizePeak` and `peakCeilingDb`. Existing format-argument and WAV APIs delegate to this path with stereo, no normalization and the prior defaults. The ceiling is always validated as finite and within -60 to 0 dB before file creation; the UI offers Off or -1/-3/0 dB ceilings. The export dialog copies all selections into one settings packet before opening the destination chooser or an overwrite confirmation, so the completed export retains the chosen settings. These options never change mixer values or undo history.

Forced mono averages the rendered channels; the stereo master therefore becomes (left + right) / 2 after track/return/master processing. A generated split-channel regression demonstrated that the pinned native renderer only selected channel zero. The exact-source render patch now constructs an averaging channel map for forced mono while retaining the prior sliced-buffer and partial-block latency corrections. Existing stereo mapping is unchanged. This work is in the offline renderer and adds no owned audio callback.

Peak normalization uses the pinned native renderer's second pass and its conservative gain policy: `min(100, ceilingGain / (measuredPeak × 1.005 + 2/32768))`. The 100× cap limits boosts to 40 dB; the headroom keeps the sample peak below the chosen ceiling. Silence remains silence. This is sample-peak normalization, not true-peak or loudness normalization. Whole files are tested against independently computed generated-signal references for stereo/mono WAV/AIFF/FLAC, including exact silent tails and preservation of mixer state. The shared temporary-file, cancellation and reentrant-export guard apply to these settings.

## Bitcrusher device

Native effect kind 4 appends an original Bitcrusher without renumbering existing saved kinds. The existing effect facade, named XML properties, strict validation, native undo and full-packet FIFO support bit depth (1–24), hold interval (1–64 samples), input drive (0–36 dB), wet output (-24–24 dB) and mix. Defaults are 8 bits, 4 samples, 0 dB drive/output and fully wet. Fractional depth continuously changes quantizer step; fractional hold intervals alternate adjacent integer lengths with one persistent sample clock shared by both channels.

At each capture, input drive precedes clipping and nearest signed PCM-style quantization. For `L = 2^(bits-1)`, the code is `clamp(round(clamp(input × drive, -1, 1) × L), -L, L-1) / L`. Ties round away from zero; integer depths therefore have the standard asymmetric signed endpoints. Digital silence remains zero. Channels have separate held samples. A countdown carries across blocks; reset clears it and samples the first new frame. Wet/output changes retain the existing 5 ms ramps. Bit depth, drive and interval changes take effect at subsequent captures; there is no oversampling, anti-alias filter, jitter, dither or reference numerical identity claim.

The maximum held-sample tail is below 8 ms at the minimum supported rate; the device reports 8 ms to the engine. Processing uses fixed scalar/array state and the existing allocation-free callback path. Tests include hand-calculated codes/ties/clipping, complete held-frame sequences at five rates, fractional intervals, drive/mix arithmetic, mono/stereo independence, silence, block splitting/reset, device state/history/editor controls, actual exported audio and runtime allocation checks.

## Noise Gate device

Native kind 5 appends Noise Gate while preserving all previous project kind IDs. Its peak detector links stereo using the larger absolute channel value. A closed gate opens at the threshold; an open gate stays open down to threshold minus hysteresis. Once below that lower threshold, it holds for the configured number of frames and then closes. Attack/release move a normalized envelope linearly by `1 / max(1, ceil(rate × milliseconds / 1000))` per frame; reopening resumes from the current envelope. Zero times switch immediately. Hold counts `ceil(rate × holdMs / 1000)` below-threshold frames.

Controls are threshold (-80–0 dB), hysteresis (0–24 dB), attack/hold (0–1,000 ms), release (0–3,000 ms), floor (-100–0 dB), Gate/Duck and mix. Defaults are -36 dB, 3 dB, 1/10/50 ms, silent floor, Gate and fully wet. -100 dB floor means exact silence; other floors use their linear gain. Duck inverts the opening envelope before floor scaling; both channels receive the same gain. Dry/wet uses the existing 5 ms control ramp. No audio is generated after input stops, so the device has no signal tail or processing latency.

Fixed scalar state and the existing parameter FIFO handle controls and reset without callback allocation. The engine's state validation/history, device ordering, bypass/removal, portable projects and native editor apply unchanged. Hand-calculated tests cover hysteresis, exact hold length, linked channels, attack/release at four rates, reopening during release, instant switching, floor and parallel duck/gate mix, plus complete-file rendering and lifecycle guards. External sidechain, sidechain filtering, lookahead, envelope metering and reference curve identity remain unimplemented or unverified.

## Peak Limiter device

Native kind 6 appends a linked-stereo sample-peak limiter with input gain (0–36 dB), ceiling (-24–0 dB) and release (1–3,000 ms). Defaults are 0 dB, -0.3 dB and 100 ms. A fixed lookahead is rounded up to the next frame at the processing rate, `ceil(rate × 0.001)` samples. The plugin reports that exact latency after initialization so the native graph can compensate it in serial and parallel paths. This is sample-peak limiting, not oversampled true-peak protection or a mastering loudness target.

A ring delays driven stereo input. A preallocated monotonic deque tracks the largest channel magnitude across the delayed frame and its lookahead window. Each peak is inserted/removed once; capacity is lookahead plus one, allocated only during preparation. Gain reduces immediately to the window's required ceiling ratio, and otherwise approaches unity with the release time constant. Both channels share gain. The deque, frame counter, delay and gain reset deterministically. No model lookup, allocation, lock, I/O or clock access is added to the callback.

There is no dry mix control: plugin bypass is the explicit unprocessed choice. No auto release, selectable lookahead, channel unlinking, true-peak/oversampling, reduction meter or reference algorithm identity is claimed. An independent brute-force window oracle verifies every sample at five processing rates, plus impulse delay, ceiling, release, block/reset behavior and runtime allocation extrema. Project, editor, undo and compensated short/resampled export tests cover the native graph integration.

Device-add menus capture the original stable track ID and resolve it against a fresh model snapshot when the asynchronous choice completes. Reordering or selecting another row cannot redirect native/Utility/external-device insertion. Missing targets reject without creating an undo edit; Cancel and unknown choices do nothing. The library-management choice remains independent of the track. UI regressions exercise reorder, insertion history, Utility, target deletion/replacement and a new project.

`Snapshot::projectGeneration` is a transient monotonically increasing token scoped to a Session object. It changes after successful New/Load replacement, including reopening a file with identical saved track IDs. It is neither serialized nor undoable; Save As, edits and rejected loads leave it unchanged. Device-menu callbacks require both this token and the original track ID. This closes the native ID-reuse case without changing the version-1 project schema.


### Mixer automation interface

The engine owns two arrangement-time automation lanes on each audio, MIDI or return track. `AutomationTarget { volume, pan }` selects the mixer parameter. `AutomationPoint { beat, value }` uses absolute quarter-note beats and decibels for volume (-100 through +6, -100 means silence), or -1 through +1 for pan. `AutomationLane { enabled, points }` carries the entire editable lane. `TrackInfo::volumeAutomation` and `panAutomation` expose immutable snapshot copies; `setTrackAutomation(trackId, target, lane)` validates and replaces one lane atomically on the message thread, inside the current native undo gesture. Points must be finite, strictly sorted by beat, unique, within 0 through 1,000,000 beats, and limited to 4,096 per lane. Adjacent beats have a minimum spacing of one millionth of a beat (with a small round-trip tolerance); their converted native timestamps must also remain strictly ordered.

The native mixer and its automation curves render these lanes; the UI never sends per-sample values. Volume interpolates in the engine's fader coordinate after converting dB endpoints; pan interpolates linearly. Clearing the curve returns the parameter to its manual value. Disabling a lane retains its points while bypassing its read behavior. The corresponding manual fader remains protected until the points are cleared, because native manual setters can rewrite single-point envelopes. Other mixer controls remain available. Automation follows project beats across tempo edits. This first interface does not expose write/touch/latch recording, arbitrary plug-in parameters, curved interpolation, clip envelopes or send automation.

The native record manager is initialized with reading enabled and writing disabled; drawing curves does not enable implicit automation recording. Mixer manual baselines are retained separately from the instantaneous values that native playback mirrors into display properties. Baseline scaffolding exists before the first manual edit, and subsequent manual edits use the native undo manager. This preserves history that crosses creation and removal of the first envelope. Staged version-1 project loading validates native curve shape, bounds, ordering, count, bypass state and explicit parameter data before replacing the current edit. Older curves without Halftrack manual metadata recover their baseline from the validated native explicit-value data when available; otherwise they use the saved mixer value, so an earlier unrecorded manual value cannot be inferred.

`automationValueToProportion` and `automationProportionToValue` expose the native fader coordinate for accurate drawing. The mixer uses its existing block updates and smoothing; this does not claim sample-accurate automation or add an independently certified real-time path.

### Device control automation

Every native device and instrument control is an engine `AutomatableParameter` holding its knob position (0–1, with the editor's midpoint skew; integer and choice controls round). The parameters are deliberately not attached to the stored setting, so playback never rewrites the manual value. `setDeviceAutomation(pluginId, parameter, lane)` validates points in the control's own units (the same ordering, spacing, count and beat rules as mixer lanes, and the control's range). It replaces the curve in one undo transaction, with beat remapping on tempo changes. `PluginInfo::automation` lists lanes with points or a disabled Read, in control units. `NativeEffectPlugin::refreshAutomation` runs on the message thread after edits, undo and load: it records per control (in a lock-free flag) whether the control reads its curve, and holds one-point curves at their value, which the engine does not stream. The audio callback copies the last manual packet, overrides reading controls with their current parameter values at block rate, and reconfigures the processors only while automation reads or just stopped. Project loading rejects curves for unknown controls, more than 4096 points, unordered or negative times, or positions outside 0–1. The automation editor lists every native control after Volume and Pan, and right-clicking a device control offers Show Automation for it.

The separate automation editor is scoped to one `Snapshot::projectGeneration`. It resolves a stable track ID before each mutation and invalidates pending gestures when the project changes. A dragged point or a typed point edit is a single undo operation. Numeric drafts survive focus changes and queued text callbacks. The editor is modeless, supports transport keys and is available from View or the device-chain Automation button. It retains its own target after main-window selection changes. Root owns its menu/window integration; the editor and native model each have independent behavioral tests.

### MIDI graph consumer retirement

A replacement native MIDI node may share a queue whose last active consumer is retired before the replacement processes its first callback. Retirement now compare/exchanges only its own identity to null; the first surviving input consumer atomically claims a vacant queue. Existing active ownership remains intact when an inactive graph retires. The permanent controlled native-node regression reproduces the original missing key and checks overlapping replacement delivery without duplicates. This adds no audio-processing callback operation and does not certify the dependency’s existing concurrent ingress/locking. Exact-source patch evidence and limits are in [MIDI consumer lifetime](research/midi-consumer-lifetime.md).


## Selected-range audio export

`AudioExportSettings::timeRange` optionally selects `[start, end)` in absolute seconds. Missing means the existing full-arrangement export. Explicit ranges must be finite, nonnegative, ordered, no later than the native 48-hour timeline limit, and cover at least one output frame after rounding both endpoints to the nearest frame. A range requires zero extra tail: its endpoint cuts the continuing mix exactly, rather than pretending later music is isolated effect decay. Whole-arrangement tail behavior remains unchanged.

Range export first renders from zero to the rounded endpoint into a temporary 32-bit floating-point WAV. This preserves prior MIDI, automation, delay, reverb and other stateful processing; starting a native render at the selected start only gives a short warm-up and loses earlier history. A second bounded streaming worker writes the selected frames to the requested container. Optional mono combines the channels, and normalization scans only the selected output channels and interval before writing with the existing peak-headroom/boost-cap policy. The temporary reader must report floating-point data before conversion proceeds.

Both stages stay within the existing export and scoped-render guards. Cancellation, write failures and invalid settings preserve the destination; successful output replaces it atomically. No clips, loop state or undo history are edited to obtain the slice. Prefix rendering costs time and temporary disk proportional to the endpoint; this is the explicit correctness-first implementation, not a random-access instrument-state cache. Generated audio tests compare complete selected files against corresponding full-render slices, including long effect history, a held synth note, native limiter latency, mono and three sample rates. Independent normalization and floating-point over-range fixtures also pass. A dedicated production export-dialog suite verifies range validation, copied settings, project-generation protection, corrected-extension overwrite, and real decoded output; the complete UI suite retains its separate native keyboard-focus checks.

The compact export dialog offers Entire arrangement, Loop range and Custom range. Loop endpoints and the project-generation token are captured when the dialog opens, regardless of transport looping. Custom values require complete finite numeric input. Explicit range mode displays a disabled zero tail while retaining the previous whole-arrangement tail selection. Validation runs before modal acceptance, including native Return activation. Settings are copied through destination/overwrite callbacks, and each stage rejects a changed project instance. Save As preserves that instance. Queued combo-box notifications for an unchanged range mode cannot clear validation errors.

### Master-volume automation extension

The engine exposes `Snapshot::masterVolumeAutomation` and `Session::setMasterVolumeAutomation(const AutomationLane&)`. This is a separate master destination, never a synthetic track ID. Its beat bounds, point count, volume law, Read/Clear behavior, gesture history and manual baseline follow track-volume automation. `setMasterGain` rejects manual edits whenever the lane has points, including bypassed points. The editor offers only Volume for Master and retains generation checks. Native master parameter IDs differ from track parameter IDs, so validation and explicit-value restoration must use the owning mixer. Master pan remains outside the public editing interface. The production editor supports Master even with no tracks, and the main-window master fader rejects stale edits after New/Load. Verification is recorded in progress.


Native single-point curves are static values and do not create an active automation stream. Attaching one lane also invalidates sibling streams. At message-thread edit boundaries, the facade updates both mixer streams and calls the supported curve-following API for each; Undo refresh follows the same static-curve semantics. This prevents a retained manual value from replacing a one-point envelope during playback. No UI timer or new audio callback is involved. Hosted signal tests cover track gain, pan and master volume, including Read off, Clear and Undo.

Master persistence validates owner-specific native parameter IDs, attached pan bounds and curve state before candidate construction. Obsolete root-master or split left/right serialization is rejected because native legacy conversion would replace modern state. When a retained manual baseline supersedes a native explicit-parameter blob, valid unowned sibling values are copied to their attached properties before that blob is retired. This preserves previously saved master balance while keeping it outside the public editor.

### REA development tooling

The optional local REA CLI is a developer analysis tool, not an application dependency. The pinned release, provider/runtime versions, integrity checks, actual fixture results and limitations are recorded in [REA evaluation](research/rea-evaluation.md). It uses isolated imports for bounded native questions; private inputs, snapshots and raw decompiler output remain in ignored artifacts. The subsequent [dispatch trace](research/rea-dispatch-trace.md) resolves two outer calls through a specific constructor/table path, while the inner graph remains unresolved. Evidence of a decoded wrapper or complete call-reference list does not establish executable feature parity.


Hosted automation tests prepare the native playback context and wait for the actual generated source file to have a mapped reader before pumping accelerated callbacks. Reopening a collected project can change the source path and leave its reader cold; native real-time playback returns silence on a cache miss instead of blocking. The test precondition has a five-second limit and fails explicitly on timeout. A cold-reload case retires its reader before that check. The measured callback count, gain oracle and tolerance are unchanged; this does not add a production load delay or certify physical device startup.

## Analysis devices

An analysis device (`effectIsAnalysis`: the Tuner and the Spectrum) passes audio unchanged. Its `NativeEffectPlugin` audio callback writes both channels it processed into preallocated rings of atomic samples, with a release-ordered frame count. `latestInput` copies the newest frames of one channel, or their mean, on the message thread and rejects a copy the writer lapped. `Session::tunerReading` and `Session::spectrum` run the pure analysers in `src/Tuner.*` and `src/Spectrum.*` on that copy, and the device editor polls them.

## Automation capture and override

Mixer and native-device setters check `Impl::capturing()` (Automation Arm while the transport records). When capturing, they write the move into the control's lane through `Impl::capture`. Otherwise they override a playing lane with `Impl::overrideLane`, inside their own transaction.

Lanes are named by key and resolved again at each use, so a pass never holds a device pointer:

- `mixer:<track>:volume|pan`;
- `send:<track>:<return>`;
- `master`;
- `device:<plugin>:<parameter>`.

Send lanes are the aux send's own engine parameter ("send level"). `Impl::setSendAutomation` writes them like the mixer's lanes: it makes the send when points arrive for one that is Off (`Impl::createSend`, shared with `setTrackSendGain`), and keeps the level set by hand as `halftrackManualSend`, because the engine plays automation into `auxSendSliderPos`. `restoreManualMixerState` loads that level and drops the send's stored parameter data; `refreshParameterValues` restores it after Undo when no points remain.

A pass keeps the lane's original points and its recorded points, and rewrites the whole lane through the ordinary lane writers with `internalAutomationWrite` set. Touch passes end in `endEditGesture`, and every pass ends in `stop()`. `overriddenLanes()` feeds `Snapshot::automationOverridden` and `reEnableAutomation`.

## Browser preview

`Session::Impl` owns a second `te::Edit` for preview, made by `createEditForPreviewingFile`. Its track plays on Cue Out, or the default output while Cue Out shares the Master Out's, with its volume plug-in at the cue volume. It plays on the same `DeviceManager`, which mixes every allocated playback context. It is created per previewed file, destroyed by `stopPreview` and before the project Edit at shutdown, and never enters the project's state or undo history.

## Cue output

The cue lives in the project's Edit state: `halftrackCueOutput` (an output name, empty for the Master Out's), `halftrackCueVolume` (dB, −6 when missing), `halftrackCueMode`, and on each track `halftrackCue` while its switch cues rather than solos. `Impl::applyCue`, run at the start of `refreshRouting` and after undo and redo, does three things:

- It resolves whether Cue Out is a separate device (switched on, sharing no channel with the Master Out) and whether Cue mode applies.
- It moves every track's and group's switch between the engine's solo flag and `halftrackCue` when the mode changes. Neither move is an undo step.
- It publishes the cued state, the cue's device ID and the gain to Halftrack's `Behaviour`, points the Edit's click output at the cue's device, and sets the preview Edit's track output and volume.

The `Behaviour` answers the cue patch's hooks: `isTrackCued` and `getCueOutputDeviceID` when graphs are built, and `getCueGain` on the audio thread from a `std::atomic<float>`. `GrooveWatcher` restarts playback when a `halftrackCue` flag changes, so the graph follows. See the [contract](research/cue-contract.md) and the [cue patch](dependencies.md#tracktion-cue-patch).

## Track names

A track's stored engine name is its own name, and empty means automatic. The engine reads an empty audio-track name as "Track N" and an empty folder name as "Submix N", so `Session::Impl::ownName` reads the state directly. `Impl::displayName` builds the name shown from:

- the track's number among audio, MIDI and group tracks;
- a return's letter;
- a MIDI track's first instrument, the first clip's name, or the type word;
- leading # replacement.

The snapshot reports it with the own name. `Impl::refreshFirstClipNames` keeps each track's `halftrackFirstClipName` and `halftrackFirstClipId` without undo after every change, undo, redo and load. Code without a Session, such as the take file names the engine asks Halftrack's behaviour for, reaches the shown name through `shownName (track)`, which calls the behaviour's `trackName`; the Session sets it at construction and clears it on destruction. See the [contract](research/track-names-contract.md).

## MIDI remote control

`MidiRemote`, owned by `Session::Impl`, gives a `MidiInputDevice::RemoteControl` of its own, holding the port's switches, to every MIDI input device with an instance in the current Edit and its Remote switch on or its Track switch off (engine `midiin` settings), except the computer keyboard and the virtual inputs that gather others (All MIDI Ins). It is reattached on load, on input refresh and every second, and holds the devices through weak references; detaching clears it from each. The [remote MIDI patch](dependencies.md#tracktion-remote-midi-patch) offers it each message on the MIDI thread before the device's instances. It takes the mapped notes and controllers, and all of them while a mapping is learned, reading a table of atomic flags that `Impl::publishRemote` rewrites on the message thread after every change, undo, redo and learn-target change. What it takes it copies into a fixed 256-entry ring under a spin lock, and the device keeps from its instances. An `AsyncUpdater` drains the ring on the message thread into `Session::handleMidiControl` or `handleMidiNote`. Those learn or apply mappings stored in the Edit's `HALFTRACKMIDIMAP`, resolving targets with the same lane keys and laws as automation capture; clip slots are pressed and released through `pressSlot` and `releaseSlot`, so mapped notes, controllers and keys follow each clip's Launch Mode. Each ring entry carries its device, so the message thread passes the input's name on; `Impl::controllerHistory` keeps each input's controllers' last values for Takeover Mode and learning. The arithmetic of takeover, the relative map modes, 14-bit pairs and the modes learning detects is the pure `remotemap` namespace (`src/RemoteMapping.cpp`, compiled without floating-point contraction); `Impl::fourteenBitHalves` holds a pair's halves until both have come, and `MidiRemote` takes a pair's fine half from track input too. Each `LaneAccess` says whether its control takes takeover (choices do not), and `Impl::pickUp` feeds `Snapshot::pickUp`.


## Poly Synth amplifier automation

Each sounding Poly Synth voice owns a preallocated amplifier clock. While the first amplifier is enabled, level and pan move in forty steps at a rate-dependent control interval. Stereo gain changes interpolate over the intervening audio samples. An edit received during a ramp starts from its current physical level or pan. Disabling the amplifier freezes its clock. A new Halftrack voice starts with the selected level and pan already settled. The original host’s control delivery clock and the lifetime of an unheard voice are separate from the measured amplifier algorithm.

## Poly Synth amplifier sustain

Amp 1 in Timed mode advances one finite exponential sustain segment per sounding note. The segment begins when the existing amplitude envelope finishes its decay. A duration edit subtracts elapsed sustain time, and a key release continues from the current envelope level. The stored duration is in seconds and spans 0.1 to 1,000. The editor and automation use the same controller curve. Newly inserted instruments select Timed. Project, rack, preset and A/B state created before that setting retain Hold. [Sustain measurements](research/analog-paired-sine.md)

## Poly Synth first-filter model

When the selected type is Low pass 24, the Filter 1 model cascades two two-state sections per channel. Separate cutoff and Q controls store hertz and physical resonance. Unmodulated real-time playback reuses the coefficients while the controls are steady. The existing Halftrack envelope, key, velocity and LFO inputs can modulate cutoff at the filter's control-block boundaries. New inserts select the measured four-pole model at 22,000 Hz and Q 0.1. Older projects, A/B settings and presets use the historical model when the selector is absent. Each block is partitioned into roughly one-millisecond control intervals. State updates reproduce the distinct rounding of the full eight-frame group and final partial group. Track and rack instruments share the same implementation. Projects and saved automation keep their existing filter selection and range. [Filter measurements](research/analog-paired-sine.md)

## Arrangement range shortcuts

The main editor matches the full keyboard modifiers before committing time-range edits. Command on macOS and Control on Windows/Linux perform ordinary edits, with Shift added for time edits. Alternate view commands pass to the menu shortcut handler. A drag-selection regression sends the fit and expand shortcuts across the middle of a MIDI clip, verifies its position and count, then verifies that plain Consolidate still works.

The Edit menu also exposes Fit to Time Range when the piano roll has both selected notes and a time range. The menu and keyboard share the existing note-scaling operation and undo transaction.

## Poly Synth saw oscillator

A Poly Synth instance prepares a shared 833-sample impulse table and holds its address through rendering. Each physical oscillator has a fixed-size impulse ring, a leaky accumulator and the same running period clock as the sine source. Saw model selects the new generator without changing waveform choice indices. Existing projects lacking the property load Classic, including their original default second shape. Fresh instruments use Analog on both oscillators. [Component and compatibility measurements](research/analog-saw.md)


## Poly Synth pulse oscillator

Pulse model selects Classic or Analog for both physical oscillators. Classic reads the existing oscillator width parameters. Analog reads the two normalized width positions, maps each to duty, and updates it on the oscillator’s period clock. The two models share the editor cells. Their parameters and automation lanes retain independent identities. Missing model fields load Classic. Each physical oscillator reuses one preallocated edge ring for its saw or pulse and shares a prepared impulse table across all voices. [Pulse measurements](research/analog-pulse.md)

Serialized native device settings and presets are parsed as finite numbers. Discrete choices must be integral before conversion. Continuous bounds are evaluated at the float precision used by the device, so a decimal representation of the minimum resonance survives a save and reopen.

New Project, track insertion, mapping and capture also require their registered keyboard modifiers. Extra modifiers cannot create a project or track as a side effect. The desktop UI suite checks both the original track identity and track count for those combinations.

## Poly Synth first-amplifier contour

Amp 1 offers exponential or linear attack, decay, timed sustain and release. Its attack, decay and release times are stored in seconds. The gain is dimensionless. A held note runs to the specified sustain level and then follows its sustain-time segment. Non-legato retriggers above 0.0001 amplitude first ramp to zero over one millisecond. The envelope exposes each frame before advancing, including the boundary sample between stages. Each sounding voice owns fixed-size state. The Standard setting uses the previous amplifier shape, and missing settings in saved projects, presets and A/B snapshots select Standard. The new contour uses the existing MIDI gate and voice allocation.

The main editor lays out the transport in logical points relative to the native content frame. The browser toggle uses the existing View command. Both Arrangement and Session retain the same transport controls and actions. The native project-window inspection command in test builds opens an existing Halftrack project in the production window with an isolated session and no hardware initialization. [Mac control-bar measurements](research/control-bar-geometry.md)

### Second editor window

One editor controller owns the Arrangement timeline, Session grid, selection and transport. The secondary native window borrows the existing grid or the timeline, ruler, overview and Arrangement mixer. Toggling Tab changes their parent surfaces and recalculates their bounds. Both edit the same Session and undo history. Closing the window returns the borrowed components before the native window is destroyed. The main window retains the browser and Info view.

For a clip drag between windows, the controller resolves the screen point against the visible desktop component and converts it into Arrangement or Session coordinates. Both directions use the same project edit and clipboard-free copy logic as dragging over a view selector.

In two-window mode the single Clip editor and Device editor also have separate parents. Shift+Tab exchanges these parents independently of the Arrangement and Session views. Each window retains its own detail visibility. The controller uses the selected clip identity when the editor is on another surface. Closing the second window retains the detail of the focused window.

Audio and MIDI clips carry the same root, scale identity and enabled state. New clips inherit the current scale. Editing the three properties writes an undoable clip change. Project loading validates their type and bounds before replacing the edit. An audio clip's scale settings are metadata available to scale-aware features. [Reference behavior](https://www.ableton.com/en/manual/live-concepts/#scale-awareness)

## Transport scale editing

The control bar, piano roll and Fit to Scale chooser use the same 35 scale names and semitone definitions. Session keeps the original project IDs and provides a separate presentation order. The control bar reads clip scale metadata from the existing Session snapshot. A multi-clip change goes through one edit gesture and modifies just the chosen field on each clip. With an empty selection, the current-scale state supplies defaults for new audio and MIDI clips. The full control and persistence behavior is in the [scale contract](research/scales-contract.md).

Secondary transport widgets share the primary transport layout and dispatch to its project edit handlers. A field keeps its own text editor while typing, and refresh synchronizes both native surfaces from session state. There is one clock, recording state and undo history. The two workspace selectors operate on their own window.

The main editor reserves a lower-left Info View beside Device or Clip when the browser ends above Detail. Full Height Browser keeps Info below the sidebar. The audio-off status control observes the current output device and opens the existing Audio Settings page. Temporary project and error messages take priority over the notice.

The macOS Edit menu registers character 8 as the Cocoa backward-delete key equivalent before JUCE's platform-specific event code. Keyboard event handlers continue to recognize backward and forward Delete in editable regions. Other platforms retain their native registrations. [Menu key observations](research/frontend-parity.md#native-key-and-enabled-state-inspection)


Edit’s MIDI tool command and the piano-roll shortcut share one editor operation. The Step Input command composes the existing virtual keyboard, track arm and clip focus operations for the selected MIDI clip. [MIDI menu commands](research/midi-tools-contract.md#entering-notes-and-reapplying-tools-from-the-menu)

The transport applies the six measured shrink allowances together. The shorter pair reaches its width limit after four rounds. The four larger inter-group gaps can give up nine further points. Compact time fields and alternate loop controls have separate visibility thresholds.

The Apple-only character palette adapter sends a message to AppKit from the UI thread. A JUCE desktop focus listener refreshes the macOS menu when the editing area changes, so native items reflect the focused text field. [Native editing commands](research/main-menu-contract.md#measured-macos-menu-keys-and-wording)


The focused editing area determines whether Edit’s group and ungroup operations target notes, devices or tracks. The piano roll routes its menu and keyboard commands through the same per-clip probability edits and undo transactions. [Note chance groups](research/note-chance-contract.md)

The File menu maps the measured Set terminology to Halftrack’s existing project, template and backup operations. The product name belongs to the visible menu. Existing project files and identifiers keep their format.

Navigate focus destinations share the existing editor focus dispatcher. Browser History Back and Forward use the same recorded category and search state as the browser arrows. A change in available history refreshes the native menu. [Menu contract](research/main-menu-contract.md)

The browser’s Sounds category uses the instrument catalog’s preset rows and installed instrument plug-in descriptions. Loading a sound uses the normal device-preset operation and selects a MIDI destination when necessary. [Browser behavior](research/browser-places-contract.md#sounds)

The built-in starter project sets display names on its Reverb and Delay instances using the engine’s existing per-device name property. Return tracks keep automatic names derived from the ordered device chain. Older projects without device display overrides retain the devices’ built-in names.

The transport root chooser keeps the numeric pitch class in the session. Its native menu rows and accessible value carry spoken pitch names. The closed field and popup each draw the same compact sharp/flat spelling. The secondary window mirrors the chooser’s selection and explicit colours. [Scale chooser measurements](research/scales-contract.md#control-bar)

Collection visibility belongs to the library alongside assignments, names and colours. Omitted visibility fields load as visible. A failed write restores both assignment and visibility. The browser rebuilds row hit targets and keyboard navigation from the visible collection IDs.

The starter Set records its primary Session workspace and first MIDI track in an optional `HALFTRACKWORKSPACE` child of the edit. The UI writes the active workspace, Clip and Device panel state, and stable track, scene and clip identities when it saves a Set, template, copy or recovery file. Opening a Set or starting from a custom template reads those fields. Older documents keep their previous view fallback. The fields are outside the edit undo history. [Factory workspace measurements](research/presets-contract.md#factory-workspace)

The primary Help View takes space from the editing area below the transport. Its sidebar visibility is an application preference loaded during normal launch. Its navigation history is local to the panel and leaves the session edit history untouched.

The Session grid lays out each track and group using its saved mixer-strip width. The default is 93 points. A two-point gutter separates each body from the following column. Painting, slot hit testing, mixer placement and control-map targets use the same column edges. The Session Main strip is 103 points wide. [Factory Session columns](research/mixer-sections-contract.md#factory-session-columns)

The transport reads `Session::audioSampleRateForDisplay()` on the message thread. The open driver supplies its negotiated rate. Without a device, both windows use the last negotiated rate in machine settings. Older setups supply the previously stored device rate when available. Each window chooses units from its own field width. [Transport measurements](research/control-bar-geometry.md#sample-rate-readout)

The Browser’s compact Up button announces its parent-folder action to assistive technology. This uses the same navigation handler as a click.
The Session grid partitions the column list into horizontally scrollable tracks and right-docked returns. Both mixer panes clip their child controls to their own bounds. Main stays fixed as the track list scrolls. Routing files and devices into the blank between the two panes uses the same geometry as the grid’s pointer targets. [Session columns](research/mixer-sections-contract.md#factory-session-columns)

Both vertical track mixer views use the same decibel fader, stereo level feed and pan dial. The Session strip places its real routing and mixer controls relative to its own bounds. Increasing its height lengthens the fader travel and keeps the track switches at the foot of the strip.

The Session strip derives audio-control visibility from the same instrument and output state used by the MIDI To selector. Undo, device changes and project recall refresh this state through the existing model snapshot.

A drag from a filled launcher slot resolves three destinations through the Session grid’s geometry. An ordinary slot receives an existing slot transfer. A blank track area supplies the addressed scene to `Session::dropSlotsOnNewTracks`, together with the source selection, anchor and copy modifier. The UI selects the returned track identity after the edit. Return and Main columns accept no clip drop. [Clip transfer behavior](research/session-clip-editing-contract.md#dropping-clips-after-the-tracks)

Session track and Main headers have a 17-point face. The first scene begins 19 points below the Session area’s top. Painted cells, pointer targeting, scene drag destinations and vertical scrolling share the same 18-point row pitch.

Device View derives its empty MIDI drop surface from the selected track’s instrument and ordered device chain. A file or Browser sample dropped there uses the engine’s single sample-load transaction on that track. Undo restores the empty chain and its drop surface.

In All, the browser matches its text query against device and preset rows and against background file indexes of the configured User Library and active browser folder. The indexes cover sample files, validated MIDI clips and projects. They merge overlapping paths and retain the earliest matching 200 paths per file type. Content filters use the existing device and clip actions. Per-window navigation history keeps the chosen content types and restores a selected result by its stable identity. The Filter View toggle and group visibility change the layout independently of the results. [Content filtering](research/browser-places-contract.md#content-filtering-in-all)

Session Main exposes one Pre/Post switch per return, looked up by stable return ID. Its output and cue selectors, cue level, solo/cue switch and stereo level fader use the same engine actions as their Arrangement counterparts.

The empty MIDI surface paints its fixed insets relative to the Device View bounds. It has no child controls; the full panel remains the instrument drop destination.

Session paints the empty column and selected scene behind each real slot. Return tracks share these row divisions and the drop area continues the selected row. Stable scene names remain available to editing commands. A stored flag identifies generated scene names so the grid can show just the current row number, while an explicitly named scene keeps its label, including a user-entered “Scene 1.” Older files retain the stored text. [Factory grid measurements](research/mixer-sections-contract.md#factory-session-grid)

Instrument replacement opens the edit’s undo transaction before creating the plug-in instance. Parameter initialization, insertion and routing then share the same undo entry, including the first edit after Undo.

In All, the browser matches its text query against device and preset rows and against a background index of sample files, validated MIDI clip files and projects. Content filters use the existing device and clip actions. Per-window navigation history keeps the chosen content types and restores a selected result by its stable identity. The Filter View toggle and group visibility change the layout independently of the results. [Content filtering](research/browser-places-contract.md#content-filtering-in-all)

Poly Synth keeps an independent sub-oscillator gain for each source. The normalized values are appended to the existing device parameter list and use the usual device editor, project and automation paths. The render loop uses fixed per-voice state for the sine phases and the saw/pulse edge impulses. [Sub-oscillator measurements](research/analog-sub-oscillator.md)

The Info panel clears its title and body when the pointer leaves a describable control. Beside Device View it occupies 231 points followed by a two-point gap. The device region keeps its existing origin.

The Help panel keeps its close, history and index controls fixed while its lesson viewport scrolls. Every index row opens a locally authored page. Page changes reset the reading position and preserve forward/back history.

The macOS screenshot comparison utility normalizes both captures into the same eight-bit Display P3 representation and rejects mismatched dimensions. It accepts physical-pixel regions and reports exact matches per region. It is a development tool separate from the application.

The All browser uses a fixed Name header and a flat list of catalog rows. Result names paint one logical point above the normal vertical centre. The 19-point list rows continue to define selection and pointer targets. With no query or Content filters, it sorts devices first, followed by files, alphabetically within each group. Searching and filtering sort matching names together. Activating the Name column toggles ascending or descending order and retains the selected result. The model retains identity keys for selection, history, activation and drag operations. Other category lists keep their own groups. [Result ordering and geometry](research/browser-places-contract.md#all-results-in-the-factory-browser)

The primary and secondary transport controls use the same button painter. The Play and Session Record marks scale around the centre of their 19-point interactive areas.

The All browser indexes Standard MIDI Files separately from saved Halftrack clips. A MIDI file uses the existing Arrangement or Session import path when activated or dragged. Collections retain its path, while imported clips hold their own MIDI events.

The built-in default project initializes normal Arrangement track heights and return fold flags in the same track state used for user edits. Opening a saved set or a custom template restores its own sizing.

The Arrangement reserves a vertical scrollbar gutter only while the tracks overflow the viewport; the timeline, track mixer and horizontal scrollbar share the resulting width.

Automation Arm is a transport control backed by an application preference that starts on. Recording, the Session clip capture engine and both editing windows observe the same current setting. Changing it leaves the edit and its undo history untouched. Existing project-local arm values are accepted on load. [Reference measurement and upgrade behavior](research/automation-capture-contract.md#automation-arm-lifetime)

The factory project builds its initial four-bar loop from beats 8 through 24 using the project tempo map. Empty engine sessions retain their own initial loop range.

On a device-free MIDI track, `Session::readTrackMixerMidiVelocity` reads the real messages arriving at the mixer. The audio callback retains one velocity per pitch and publishes the strongest held key and recent attack through lock-free atomics. Device View reads once per UI tick. On track or project selection it discards stale attacks while retaining the current held value. MIDI metering uses runtime state and adds no project data or undo steps. [Measured MIDI meter](research/frontend-parity.md#device-chain-input-meter)

The native Session clip-drag acceptance test sends Option for copy on macOS and Ctrl on Windows and Linux. The three-platform CI matrix compiles this same test with each target’s JUCE platform definitions.

Editor split/cycle comparisons treat endpoints separated only by floating-point roundoff as the same clip edge. The comp command and its split validation use the same predicate to avoid selecting an adjacent take or attempting to split off a microscopic fragment.

The Arrangement ruler allocates 17 points to bar numbers, 11 to the loop brace and 13 to scrub and locators. These boundaries drive painting, hit testing and the Arrangement track origin. Time-signature markers add their own 16-point lane. The 21-point clock footer is a horizontal scrollbar with direct time-based dragging, keyboard and accessibility range operations. [Native ruler bands](research/timeline-navigation-contract.md#native-arrangement-ruler-bands)

New Session MIDI clips start with an empty stored name. The Clip editor supplies its own visible heading for an unnamed clip. The grid and automatic track naming use the stored name, and the clip ID identifies it through rename, undo and reload.

The main MIDI editor initially keeps 448 points of vertical space while the main window resizes, subject to the available workspace. Dragging its divider selects a custom size. Zooming the editor to full height retains its own layout.
