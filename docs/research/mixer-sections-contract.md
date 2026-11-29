# Mixer sections contract

The reference's View menu shows and hides the Session mixer's sections, and its Set keeps the choice. Its built-in default Set (sha256 aeec3f07599da0a61cc86fd9ddeb78a5ce61fe473f676d50c1ae3e281c289a1f, read 2026-10-22) has these view states:

| Section | Shown at first |
| --- | --- |
| `SessionIO` | yes |
| `SessionSends` | yes |
| `SessionReturns` | yes |
| `SessionVolume` | yes |
| `SessionTrackOptions` (Track Delay) | no |
| `SessionCrossFade` | no |
| `SessionTrackPerformanceImpactMeter` | no |
| `MixerInSession` (the whole mixer) | yes |

## Halftrack

- **The sections.** View > Mixer Controls shows and hides six of them; `Session::setMixerSections` sets them. Each strip lays out only the sections shown, and the strips are as tall as those sections need.
  - **In/Out:** the tracks' Audio From or MIDI From chooser and the channel or tap chooser under it ([track inputs](track-inputs-contract.md)), their monitoring as the reference's three switches (In, Auto and Off, one lit), their Audio To chooser, and the Main strip's Cue Out and Main Out in line with the last two.
  - **Sends:** the send knobs.
  - **Return Tracks:** the return tracks' columns.
  - **Mixer:** pan, volume with its meter, and the activator, solo and arm switches. On the Main strip, the Solo/Cue switch, the cue volume and the volume.
  - **Track Options:** Track Delay.
  - **Crossfader:** the tracks' A/B assignment and the Main strip's crossfader.
- **The whole mixer.** In the Session View, View > Mixer (Cmd/Ctrl+Option+M) hides and shows it; the clip grid takes its place. The entries' names are the reference manual's (2026-10-24; see [the Arrangement's mixer](#the-arrangements-mixer-2026-10-24)).
- **Defaults and storage.** The defaults are the reference's. The choice is kept with the project as view state, outside the undo history.
- **Missing.** The Performance Impact section is not offered.

## Evidence

`tests/TrackOrderTests.cpp` checks the defaults, that a choice marks the project changed without an undo step, that a new project has the defaults, and that a saved choice reopens.

The UI suite checks:

- that Track Delay and the crossfader are hidden at first;
- that View > Mixer Controls shows them, the strips growing by 46 pixels;
- that hiding In/Out hides the routing choosers and shortens the strips by 65 pixels;
- that showing In/Out again brings them back;
- that hiding the Returns removes the return's column, and showing them brings it back;
- that Cmd/Ctrl+Option+M hides the whole mixer and shows it again, leaving MIDI Map Mode alone.

## Arrangement Track Controls (2026-10-24)

The reference's View menu has an Arrangement Track Controls submenu (In/Out, Volume, Track Options, then Returns: `aio`, `avol`, `atop`, `aret`), and its default Set keeps them as ArrangerIO, ArrangerVolume, ArrangerTrackOptions and ArrangerReturns: In/Out, Volume and Returns on, Track Options off. Halftrack's `Session::ArrangementControls` keeps them with the project as view state, outside the undo history.
- **In/Out** shows the Arrangement headers' input and monitor (a return's send position).
- **Volume** shows their volume and pan.
- **Track Options** shows Track Delay under them, on a header tall enough.
- **Returns** shows the return tracks in the Arrangement; hidden, their lanes take no height.
- In the Arrangement, Option+Cmd+I and Option+Cmd+R toggle In/Out and Returns, as the reference's keys there do; in the Session they stay the mixer's.

The track order suite saves and reopens chosen controls; the UI suite hides and shows each part of a header and the returns.

## The Arrangement's mixer (2026-10-24)

### Evidence

- Live 12 manual, [Arrangement View](https://www.ableton.com/en/live-manual/12/arrangement-view/) section 6.15 and [Mixing](https://www.ableton.com/en/live-manual/12/mixing/) sections 18.1, 18.4 and 18.7, consulted 2026-10-24. The Arrangement View has a mixer at its bottom. View > Mixer, Cmd/Ctrl+Option/Alt+M or the mixer view control in the window's bottom right corner shows it. A menu toggle beside that control shows or hides mixer components. View > Mixer Controls sets which controls the mixer shows. The manual names two of its entries: Return Tracks, and Track Options, which shows Track Delay. Performance Impact indicators, track delays and the crossfader appear only in the mixer.
- The reference's built-in default Set (see above) keeps `MixerInArrangement` off and `ArrangerMixerIO`, `ArrangerMixerSends`, `ArrangerMixerReturns` and `ArrangerMixerVolume` on, with `ArrangerMixerTrackOptions`, `ArrangerMixerCrossFade` and `ArrangerMixerTrackPerformanceImpactMeter` off. Its song preferences (`ASongPrefData`, Live 12.2.1 arm64, constructor 0x102455a08) have the same defaults.
- Static reading of the menu toggles (Live 12.2.1 arm64, `TGlobalMenuCmdHandler::OnToggleSongPrefRemoteable<cmd>`, for example 0x10028cc94 for `mixr`). Each toggle looks up its preference by command in 0x10028c12c and flips it.
  - A shared table holds `fhbr`, `retu`, `aio`, `avol`, `atop`, `aret` and `lock`.
  - Otherwise the table depends on the focused window's view type: 0 for the Arrangement, which also holds `over` → ArrangerShowOverView. In the Arrangement, `mixr`, `io`, `fxsl`, `send`, `vol`, `topt`, `crsf` and `prfi` reach the `ArrangerMixer…` preferences. In the Session they reach `MixerInSession` and the `Session…` preferences.
  - `retu` (Mixer Controls > Return Tracks) is in the shared table at the offset of `SessionReturns`, so it is the Session mixer's in either view. The offsets were mapped to preferences by declaration order. They agree with the `a…` entries and with `over`.
- `LArrangerMixerManager` (0x1037b69c0) subscribes its return visibility to the song preference at +0x228, `ArrangerReturns`, which Arrangement Track Controls > Returns toggles. Nothing in the menu reaches `ArrangerMixerReturns`.
- Navigate > Focus Mixer (`fomx`): its enable callback (0x100289d14) returns true only while the focused view type is the Arrangement. Its action (0x100289cd4) sets `MixerInArrangement` on and then focuses a view.
- The Mixer Controls' FX Slots item (`fxsl`) is added only when a run-time feature flag is registered (see the [menu contract](main-menu-contract.md)), so it is left out.

### Halftrack

- **Showing it.** In the Arrangement, View > Mixer, Cmd/Ctrl+Option+M and the mixer view control show and hide the Arrangement's mixer. In the Session they act on the Session's. `Session::arrangementMixerSections` keeps it with the project as view state, hidden at first.
- **Where.** Under the tracks, the bottom time ruler and the scroll bar, above the detail view. It takes the height its sections need and leaves the tracks at least 160 pixels.
- **Strips.** The Session mixer's strips, side by side in the tracks' order: a group's strip comes before the tracks in it, and a folded group hides them. Each strip sits under a title bar in its track's colour. The Main strip follows the last strip, or keeps the right edge once the strips scroll. A title selects its track (Shift adds it to the selection). A group's title selects the group, and its triangle folds the group. A title's menu is the track's header menu. The controls are the tracks' own, so moving one moves it in the Session's mixer and the Arrangement's headers too.
- **Sections.** View > Mixer Controls shows the sections of the mixer of the view shown. Its entries are In/Out, Sends, Mixer, Track Options (Track Delay), Crossfader and Return Tracks. Return Tracks is the Session mixer's in either view, as the reference's is. The Arrangement's mixer shows the returns when Arrangement Track Controls > Returns does.
- **The mixer view control.** It sits at the right end of the status bar, lit while the mixer of the view shown shows. Its arrow opens the Mixer Controls.
- **Focus Mixer** (Option+Shift+M) is the Arrangement's. It shows the Arrangement's mixer and gives it the keys. There Left and Right select the strip beside the selected one. In the Session it is greyed.
- **Taller faders.** Dragging the top edge of either mixer up makes its faders and meters taller, and dragging it down returns them to their usual height, no shorter; the Session's leaves the clip grid at least a row. Each mixer keeps its own height with the project as view state (`MixerSections::extraVolumeHeight`, up to 600 pixels more), as the reference keeps `ViewStateSessionMixerVolumeSectionHeight` and `ViewStateArrangerMixerVolumeSectionHeight` with its Set (120 at first in its default Set), after its manual's section 18.1.1: "dragging upwards on the top of the mixer will extend the height of the track meters".
- **Column widths.** In the Session, a track's or group's column widens or narrows by dragging its right edge in the title row, from 60 to 400 pixels, the ordinary columns after it moving along, and its clip slots and mixer strip with it. Each width is kept with its track or group in the project, outside the undo history (`Session::setSessionWidth`), as the reference keeps each track's `ViewStateSessionTrackWidth` (manual section 18.2: tracks' edges drag their width in the Session View).
- **The decibel scale.** A strip at least 150 pixels wide whose meter is at least 120 pixels tall shows a scale beside the meter, marked every 12 dB from 0 to -60 on the meter's own scale, as the manual says a widened track's taller meter gains one (section 18.1.1). Track, group and Main strips show it, in either mixer.
- **Missing.** The Arrangement mixer's own strip widths, Performance Impact and FX Slots.

### Evidence in Halftrack

The track order suite checks:

- that the Arrangement's mixer starts hidden, with In/Out, Sends and Volume shown and Track Delay and the crossfader hidden;
- that showing it and choosing its sections is view state, apart from the Session mixer's;
- that a new project hides it, and a saved choice reopens;
- that both mixers' faders start at their usual height, a taller one than allowed stops at the limit, and each keeps its own;
- that Session widths outside 60 to 400 pixels, or for no track, are refused, a width is kept with the project outside the undo history, and 0 restores the default.

The UI suite checks:

- that View > Mixer and Cmd/Ctrl+Option+M show the mixer in the Arrangement, with a strip for each column, under the tracks and above the detail view, the Session's mixer untouched;
- that its faders are the tracks' own;
- that Track Options shows its Track Delay but not the Session's;
- that Return Tracks stays the Session's, while hiding the Arrangement's returns hides their strips;
- that a title selects its track, and Left and Right step along the strips;
- that the mixer view control hides it and follows the Session's mixer in the Session;
- that Focus Mixer is greyed in the Session, and in the Arrangement shows the mixer;
- that dragging the Session mixer's top edge up makes its strips and faders taller without an undo step, and dragging it far down returns them to their usual height; and that the Arrangement mixer's edge does the same for its own;
- that a column's edge widens it, moving the columns after it and widening its strip, without an undo step, narrows it no further than 60 pixels, and returns to the usual width;
- that a strip at its usual size shows no decibel scale, and widened and made taller shows one.

## Installed Mac Arrangement mixer

At window widths 1,280 and 1,710, the open mixer in the generated one-audio, two-return set measured 667 and 1,097 pixels wide respectively. At both widths it was 344 pixels high. Channel titles were 74 by 17 pixels, separated horizontally and vertically by two pixels. Main occupied the last 84 pixels. The returns began 236 and 160 pixels from the right edge. The single audio channel began at the left. The extra space was entirely between the audio channel and Return A.

Within the 325-pixel strip below the title and divider, input, input channel, monitoring and output destination began at y=13, 29, 55 and 81. The two sends were 27 by 32 pixels at (7,120) and (40,137). Pan started at (8,196), the activator at (9,230), solo at (9,257) and arm at (9,274). The 29 by 112 pixel fader began at (41,178) on the ordinary track and (48,178) on Main. Main cue and output destinations began at (3,66) and (3,97), with the crossfader at (3,299). These measurements used In/Out, Sends, Mixer and Crossfader visible.

Halftrack docks the returns beside Main when its width permits, leaves the ordinary tracks scrollable and retains saved column widths. On a narrow mixer the returns join the scrollable columns. Larger track counts, group-strip sizing, peak hold and exact fader artwork still need paired verification. The current route menu combines destination and channel selection.

The original Main channel carried the Pre/Post switches for the returns. The 28-by-15 switches began at (12,128) and (46,145) inside its strip. Each Halftrack switch follows a stable return track ID and updates its send mode through the same action as the timeline header. The narrow monitoring row uses a 15-pixel In button, 29-pixel Auto and 22-pixel Off with single-pixel gaps.


## Arrangement fader and stereo meter

The installed 12.2.1 Mac application opened three independently generated audio sets containing known gain and pan values. Four volume controls per set supplied twelve positions. The existing −65 dB fixture supplied a thirteenth. The reference control reported its actual gain through Accessibility at each setting. The following thumb center rows are logical pixels from the top of a 29-by-112 pixel control. Pixel rows are zero-based; the triangle crosses each row's center.

| dB | −70 | −65 | −60 | −48 | −36 | −24 | −18 | −12 | −6 | −3 | 0 | +3 | +6 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Thumb row | 108 | 106 | 102 | 90 | 75 | 55 | 45 | 35 | 24 | 19 | 14 | 8 | 3 |

The 13-pixel meter starts at x=14 and has two dark channel fields, a one-pixel separator at x=20 and a unity mark through both channels on row 14. The neutral thumb uses RGB (181,181,181). The idle channel field uses (24,24,24), its divider (62,62,62), and the unity mark (134,134,134). The 6 dB ticks alternate in brightness. The thumb remains inside the control at either extreme.

The fader interpolates between measured display graduations. Its on-screen thumb and pointer input share the same mapping. Session still applies the recovered audio gain law when given the selected decibel value. The non-reference stereo test injects independent left/right peaks and checks which pixels light. The original captures were stopped. They do not measure illuminated meter colours, smoothing, overload hold, or the clear-on-click readout.


## Pan, send and cue dials

The generated sets provided nine pan settings, six send levels (−50 through 0 dB) and a cue at unity. The pan needle pivots at (13.5,20.5) in a 27-by-33 pixel control. Send and cue needles pivot at (13.5,14.5) inside 27-by-32 pixel controls. Pixel centers five through nine pixels from the pivot isolate the pointer from the ring and label. The neutral pan points up. Full left and right measured −150 and +150 degrees. The cyan pan/send arc used RGB (3,195,213), and the cue arc used (60,106,182).

| Pan setting | −1 | −0.75 | −0.5 | −0.25 | 0 | +0.25 | +0.5 | +0.75 | +1 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Original needle angle, degrees | −150.0 | −111.8 | −73.7 | −37.9 | 0.0 | 37.9 | 76.2 | 112.1 | 150.0 |

| Send level, dB | −50 | −36 | −24 | −12 | −6 | 0 |
| --- | --- | --- | --- | --- | --- | --- |
| Original needle angle, degrees | −111.8 | −78.6 | −31.0 | 59.2 | 105.1 | 150.0 |

Halftrack draws the independent graphics directly on its existing sliders. Pan uses its linear control position. Sends and cue use their own level conversions. The UI tests measure the rendered needle angles from pixels, confirm that the controls receive hits and check the resulting track pan and send gain. The comparison fixture uses the actual reference track gain and stored palette indices.

## Factory Session columns

In the isolated factory Set at 1710 × 1055 points, the four ordinary track headers measured 93 points wide, beginning at x = 319, 414, 509 and 604. Clip slots used the same x coordinates and widths. The two returns measured 93 points each and Main measured 103. The saved factory Set contained the same six widths of 93 and Main width of 103.

Before the correction, the first four Halftrack mixer strips were 120 points wide and began at x = 319, 439, 559 and 679. The native measurements after the correction showed four 93-point strips at x = 319, 414, 509 and 604. The mixer, clip slots, title, stop row and control mapping now use the same track body. A two-point gutter follows each one. An explicit project width sets the body of that track or group. The Mac interaction checks exercise both sides of the gutter and drag-resized strips.

The factory reference pins A-Reverb, B-Delay and Main to the right of the Session area. With the Help pane open in both 1710 × 1055-point windows, native Halftrack and reference measurements agree on all seven x positions and widths. The returns begin at 1123 and 1218, and Main begins at 1313. All three lie beyond a blank space for adding tracks. During horizontal scrolling, ordinary tracks and their hit targets clip to their own area. When the returns would leave less than one ordinary default strip visible, they share the horizontal scroll while Main stays fixed. The factory reference established wide-window placement. The narrow-window fallback is covered by Halftrack interaction tests. Internal control sizes and vertical positions still differ.


## Factory Session audio strip

The native factory workspace was inspected on macOS at a window width of 1,710 points. Track 3 Audio started at x = 509. On its routing rows the input, monitoring and output each spanned 87 by 15 points at x = 512 and y = 571, 613 and 639. Pan was at (520, 754, 27, 33) and the volume control was at (553, 736, 43, 112). The track activator, solo and arm were stacked at x = 521 and y = 788, 815 and 832, with sizes 25 by 25, 25 by 15 and 25 by 15. The adjacent audio track had the same geometry shifted 95 points to the right. The original exposes a separate output-channel selector. The Session return inputs, send section and moving meter response still need separate work.

In the factory set both instrument-free MIDI strips exposed the activator, solo and record-arm switches. The native accessibility tree reported no Track Volume, Track Pan or audio sends on either MIDI strip. Those controls were present on both adjacent audio tracks.

The reference factory headers have a 17-point face starting at y = 100. All eight scene rows have a 17-point face, starting at y = 119, 137, 155, 173, 191, 209, 227 and 245 in all six track columns and in Main. Halftrack previously advanced 24 points per scene.

On the installed ARM64 build, the Session mixer panel’s track-width callback at 0x103a2082c invokes the shared child-layout path at 0x103a18980. Its direct calls include the send layout at 0x1039ee720, routing at 0x1039d665c and volume controls at 0x103a55cb4. The send layout alternates children between two containers. These routines establish the layout path. The listed screen rectangles come from the running application.

The factory Main strip begins at x = 1313. Its two output selectors start at x = 1316 and y = 624 and 655. The A and B send tap buttons are 28 × 15 at (1333, 686) and (1367, 703). Solo/Cue and Preview/Cue Volume begin at (1331, 798) and (1331, 815). The stereo fader occupies (1364, 736, 43, 112). These are functional controls in the Session Main strip. Main Pan occupies (1331, 754, 27, 33). The original centred Main control and the centred Return A track pan have identical pixel values throughout their 54 × 66 physical-pixel rectangles. Halftrack reuses its measured track-pan rotary drawing. The real Halftrack window reported (1331, 754, 27, 33). At centre, 3,243 of 3,564 physical pixels matched the original exactly, with mean RGB channel difference 0.588 on a 0–255 scale. The Halftrack accessible value uses the formatted centre label C. The original native snapshot reported 0. The Main peak-hold readout remains under comparison.

## Factory Session grid

A stock Set opened in a separate instance of version 12.2.1 at 1710 × 1055 macOS points, captured at 2× display scale. The first empty slot had a solid `#b0ddeb` background. Other cells in the selected track and selected scene used `#464646`. Ordinary cells and the blank track area used `#363636`. The blank area continued the selected scene band. Return tracks had one-point row separators, in `#242424`, without stop squares in their cells. An ordinary empty slot’s `#1e1e1e` stop square measured 9 × 9 points, four points from the top and left. The selected column fill continued below its last slot. The drop hint was centered horizontally in the blank, and vertically against the eight scene rows. Main displayed right-aligned scene numbers in `#b5b5b5`.

The private paired capture region starts 19 points below the headers and spans 1097 × 418 points. Tests sample the actual component painting on both sides of the selections, at the stop-square edge, and across return and ordinary-track gutter positions. Native screenshot comparison found all 635,360 physical pixels of the four ordinary columns plus gutters and all 317,680 pixels of the two return columns plus gutters matched in that region. The whole region matches at 1,830,489 of 1,834,184 physical pixels (99.799%). The blank including its text matches at 706,087 of 708,928, and the numbered Main column at 171,362 of 172,216. A repeat capture after integrating the factory header colors and sample-drop fix reproduced those same counts. Text and scene triangles still have raster differences. The selected colored-clip, running, queued, group, edited-label and alternate-theme appearances have separate states and are outside this factory screenshot comparison.
