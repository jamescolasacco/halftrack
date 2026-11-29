# Clip scale contract

MIDI clips carry a scale, after the reference's scale awareness ([Editing MIDI: Using Scales](https://www.ableton.com/en/live-manual/12/editing-midi/), consulted 2026-10-20). The piano roll highlights the scale, and the Fit to Scale note tool moves notes into it. The transport, piano roll and Fit to Scale chooser offer the 35 scales measured in the installed 12.2.1 musical lookup.

## Interface

- `setClipScale(clipId, ScaleSettings)` sets a MIDI clip's scale in one undo step. Roots past B, unknown modes and unknown clips are rejected.
  - `enabled` turns the scale on.
  - `root` is a pitch class from C (0) to B (11).
  - `mode` is one of `scaleModeCount` scales, appended only.
- `ClipInfo::scale` reports it, and duplicated or copied clips keep it.
- `scaleIntervals(mode)` returns a 12-bit mask of semitones above the root. Project IDs retain their initial meanings. The ordered `scaleMenuOrder` maps displayed rows to those IDs. For example, Mixolydian is the fourth choice and has project ID 5.
- `inScale(scale, pitch)` tests membership; every pitch is in a disabled scale.
- `fitToScale(scale, pitch)` returns the nearest scale pitch, with ties going down.
- The Fit to Scale note tool (Transform menu) applies that to the chosen notes. Its root and scale default to the clip's scale.

## Piano roll

The header's Scale switch, root menu and scale menu edit the clip's scale, as the reference's Scale Mode does. With it on, the scale's keys are marked beside the piano keys.

Options > Scale Highlighting (K), off at first, applies to every clip, as in the reference ([Editing MIDI](https://www.ableton.com/en/live-manual/12/editing-midi/), consulted 2026-10-24). With it on and a clip's scale on:

- rows of scale notes are lighter;
- root rows are tinted, and the root's keys more strongly marked;
- rows outside the scale are darker.

## The current scale (2026-10-26)

As the reference's manual describes, the clip in the foreground gives newly created MIDI clips their scale: "newly-created MIDI clips will inherit the most recently selected clip's scale setting". The reference keeps this as its Set's current scale.

- `Session::currentScale` and `setCurrentScale` hold it. The clip view sets it to the shown MIDI clip's scale (its switch, root and scale) whenever it refreshes.
- MIDI clips drawn in the Arrangement or a slot, captured, and recorded (Arrangement and Session takes) take it. Pasted, duplicated and imported clips keep their own.
- It is kept with the project (`halftrackCurrentScale`, `halftrackCurrentScaleRoot`, `halftrackCurrentScaleMode` on the Edit), outside the undo history. A new project starts without one, and invalid values reject a load, keeping the open project.

## Control bar

The transport includes a scale switch, root chooser and scale name chooser. With a MIDI clip selected, these show its settings even when the device panel is open. A field change applies to every selected MIDI clip in the Arrangement or Session in one undo step. Unrelated settings on each clip are preserved. With different roots or modes in a selection, the corresponding chooser shows an asterisk until the user chooses a shared value. With different enabled states, the Halftrack button marks the mixed state with an asterisk. With no selection, a change supplies the default for newly created MIDI clips. Selection-follow updates the in-memory creation default, outside the edit undo history.

The transport root chooser lists twelve pitch classes. Its five accidental rows show both enharmonic names, and the closed field keeps the same notation. For example, selecting the seventh row shows **F♯/G♭**. The accessible value spells the signs out as “F sharp /G flat”. It keeps the same root ID (6 in the project, 7 in the chooser).

The installed macOS 12.2.1 application was measured on a generated project. The closed field and every popup row measured 44 × 17 logical points. The first and seventh rows began 102 points apart. The reference’s external accessibility interface returned all twelve names and the selected value. A private image of the menu and a second image after selecting the seventh row confirmed the printed signs. Undo restored C, the project title and the original project file checksum. Switching Scale Mode on changed the foreground from RGB 105 to 181 on the same RGB 54 neutral background. The popup used RGB 36 behind normal rows and RGB (176, 221, 235) behind the selected row in the measured theme. In paired 2× macOS captures of the closed F♯/G♭ field, both used the measured background and text colours. The ink bounds of each of the five signs and letters and the arrow agreed within one physical pixel. Of the 2,992 field pixels, 2,520 had identical RGB values. Letter shapes and smoothing still differ. The measurements apply to the transport. The piano roll and Fit to Scale root spellings still need their own comparison.

The three control roles and names were observed in the local 12.2.1 control bar. The selection rules are described in [Live Concepts, section 3.13](https://www.ableton.com/en/manual/live-concepts/#scale-awareness), the [Keys and Scales FAQ](https://help.ableton.com/hc/en-us/articles/11425083250972-Keys-and-Scales-in-Live-12-FAQ) and the [Live 12 release notes](https://www.ableton.com/en/release-notes/live-12/).

At this revision, selecting an audio clip disables all three controls for that selection. Audio-clip scale storage, playback-driven scale focus and the reference's partial fill for a mixed enabled state require further work. The project continues to read the existing scale properties. Projects without them use the existing C Major defaults with Scale Mode off.

## Folding

View's Fold to Notes (F) and Fold to Scale (G), after the reference's, apply to every MIDI clip; the reference's menu builder puts them after Fold Selected Track, between separators (see the [menu bar contract](main-menu-contract.md)).

- Fold to Notes shows only the rows with notes, in the edited clip and the clips shown with it; a clip without notes shows every row. The note editor's Fold switch shows and sets it.
- Fold to Scale, available while the clip's scale is on, shows the scale's rows and any row with notes.
- With both on, the rows with notes show.
- Dragging a note up or down moves it by rows, so folded it lands on the next row shown. The rows stay as they are until the drag ends.
- They belong to the window and are not saved with the project.

## Measured scale vocabulary

The local 12.2.1 root menu exposed twelve pitch classes, including sharp and flat names for each accidental. Its visible scale menu exposed the first 23 modes through Bhairav. Two independent tables in the Apple Silicon build gave all 35 mode names in the same order. The root and scale selection remained unchanged after opening and closing the menus.

| Chooser positions | Ordered modes |
| --- | --- |
| 1–7 | Major, Minor, Dorian, Mixolydian, Lydian, Phrygian, Locrian |
| 8–14 | Whole Tone, Half-whole Dim., Whole-half Dim., Minor Blues, Minor Pentatonic, Major Pentatonic, Harmonic Minor |
| 15–21 | Harmonic Major, Dorian #4, Phrygian Dominant, Melodic Minor, Lydian Augmented, Lydian Dominant, Super Locrian |
| 22–28 | 8-Tone Spanish, Bhairav, Hungarian Minor, Hirajoshi, In-Sen, Iwato, Kumoi |
| 29–35 | Pelog Selisir, Pelog Tembung, Messiaen 3, Messiaen 4, Messiaen 5, Messiaen 6, Messiaen 7 |

The arm64 executable slice had SHA-256 `b37cb738442bba7787457fe751b0e3f9fbdabc662d8d491d1d9aa46b120bd3fc`. Using Unicorn 2.1.4 and an isolated stack, the bounded initialization block `[0x10452ff40, 0x10453093c)` produced 35 records, each 80 bytes. Each record carries a name, semitone offsets from byte 24 and a count at byte 72. The separate UTF-16 name array at `0x106121090` agreed with every name and its position. The initialization block has SHA-256 `59c823e1a13d321bd9c732e5f84ef0e9a5201a5698de1c9f85790213610d9b66`.

For an independent pitch check, the measured semitones were supplied to the original pitch mapping routine at `0x104530e30` (`0x108` bytes including the return, SHA-256 `2283deb00a03b3c2baada220481841add81810f3c529e7b252f1fa93051d6293`). All 53,760 combinations of menu position, chromatic root and MIDI pitch were evaluated. A pitch belongs to the current scale if the original routine returns it unchanged. Halftrack's portable MIDI test hashes those booleans in the same order (FNV-1a 64, `afdd77ee21225495`). It separately checks the names and order (`4a10e8b1507aa50e`, UTF-8 with zero separators), and the masks of all sixteen pre-existing project IDs.

For the 53,564 combinations whose nearest note was inside the MIDI range, the reference routine also agreed with Halftrack's lower-on-tie fitting behavior. The routine produced an out-of-range neighbor in 196 edge cases. Halftrack edits keep pitches in 0–127. The full reference note tool's treatment of those edges has yet to be measured through a clip edit.

## Projects

The scale is stored on the MIDI clip (`halftrackScale`, `halftrackScaleRoot`, `halftrackScaleMode`). Loading rejects values on anything but a MIDI clip, and non-integer or out-of-range values, and keeps the open project.

## Evidence

`tests/MidiToolTests.cpp` checks:

- membership in C major and A minor, and in a disabled scale;
- nearest-tone fitting, including ties and pentatonic gaps;
- every named mode, the complete pitch-membership fingerprint and stable project IDs;
- the Fit to Scale tool's note results;
- rejection rules;
- undo and redo;
- duplication;
- reopening;
- rejection of an unknown saved mode.

The same suite gives a project D minor as its current scale and finds a drawn clip and a slot clip taking it, undo leaving it, the project reopening with it, an invalid saved root rejecting the load, an invalid scale ignored, and a new project starting without one.

The UI suite sets D minor from the header controls, finds it become the current scale, opens Fit to Scale with that scale, undoes the change, and captures a snapshot. It also checks F and G folding the rows to the notes and to the scale, a note dragged a row moving to the scale's next pitch, and K dimming the rows outside the scale.

## Not implemented

- Scale-aware devices.
- Microtonal tunings.
- Comparing the piano roll and Fit to Scale root choosers, and the full note tool’s MIDI boundary behavior.
