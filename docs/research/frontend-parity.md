# Opening-window and menu evidence

## Menu shortcuts on macOS

Two first-hand Accessibility captures from the installed Live 12.2.1 contained 112 top-level menu rows with a keyboard shortcut. The table compares those rows with Halftrack source `ebfe0d4`. A matching row means that the same menu offers a corresponding action with the observed key and modifiers. The comparison permits different wording and context-sensitive titles. It does not establish identical labels, menu positions, enabled states, keyboard focus or results.

| Menu | Captured rows | Corresponding action and chord in Halftrack | Observed rows absent from Halftrack's menu builder |
| --- | ---: | ---: | --- |
| File | 6 | 5 | Close Window |
| Edit | 30 | 28 | Apply Transformation/Generator and the system Emoji & Symbols command |
| Create | 9 | 9 | — |
| Playback | 9 | 9 | — |
| View | 32 | 29 | Second Window, Help View and the patch-environment window |
| Navigate | 14 | 7 | Control Bar, Help View, Clip Panels, Previous Neighbor, Next Neighbor and the two browser history commands |
| Options | 12 | 11 | Step Input Mode |
| **Total** | **112** | **98** | **14** |

For example, the time-range fit command has the observed Command–Option–J. The clip expansion has Command–Option–E but the Halftrack menu calls it “Full-Size Clip View.” The root and modifier keys for seven focus destinations match even though Halftrack prepends “Focus” to their titles. The two browser history shortcuts have separate key handlers while the browser is open. The missing entries count concerns menu exposure; Cocoa can also supply system commands. Arrangement recording swaps F9 and Shift–F9 with the record preference. This comparison uses the captured preference state. Options differs visibly in its scale highlighting label too.

### Paired application menus

The native macOS menu capture from Halftrack at `017ea07` plus responsive layout changes contained 99 shortcut rows across the same seven menus. Halftrack had reopened a generated one-track audio project in Arrangement with the engine off, Device View open, no clip selected and empty undo history. The reference and Halftrack use separate generated projects. The earlier reference captures do not establish identical focus or time selection.

| Menu | Reference rows | Halftrack rows | Identical title and chord | Same chord in same menu |
| --- | ---: | ---: | ---: | ---: |
| File | 6 | 6 | 1 | 6 |
| Edit | 30 | 27 | 18 | 26 |
| Create | 9 | 9 | 7 | 9 |
| Playback | 9 | 9 | 4 | 9 |
| View | 32 | 30 | 24 | 30 |
| Navigate | 14 | 7 | 0 | 7 |
| Options | 12 | 11 | 10 | 11 |
| **Total** | **112** | **99** | **64** | **98** |

Each identical title-and-chord row appeared in the same relative order in the two captures. Among the 98 shared chords, 34 rows had different wording. Some come from differences in product terminology, capitalization or what is selected. For instance, the Halftrack content editor and Zoom command both change their names with the selection. In the two empty undo histories, each application used its own wording for Undo and Redo. All seven captured Halftrack Navigate commands prepend “Focus” to their titles. The captures omitted the enabled flag, so they cannot establish an enablement mismatch.

There were 14 reference chords without an identical key-character/modifier pair in Halftrack’s corresponding menu. In Edit, plain Delete gave no matching character row, and Delete Time used ASCII DEL (127) in Halftrack versus Backspace (8) in the reference. The Halftrack edit handlers recognize both keys. The TSV alone cannot establish which physical key events invoke each command. File’s native Close Window and View’s Second Window were both present in this build. The Halftrack capture’s SHA-256 is `4d171d6619bd94904cfa6dd07633faac6bc328915d03f35cafa271e61f7f6ba1`.

### Native key and enabled-state inspection

A later, passive inspection read each immediate menu item's title, enabled flag, key character, modifiers, glyph and virtual key from both macOS processes. The reference was in Session View and the Halftrack project reopened in Arrangement. Across Edit, Create, Playback and Options there were 55 common chord values. Enabled flags agreed on all nine Playback chords and differed on seven Edit, two Create and five Options chords. For instance, Create offered Insert Scene in the reference and Insert Silence in the Arrangement fixture. Different views and focus limit behavioral conclusions from those discrepancies.

Both applications disabled Undo, Redo and Delete in these fixtures. The reference exported Backspace (character 8, virtual key 51, glyph 23) for Delete and Delete Time. Halftrack exposed no key for the first and forward Delete (character 127, virtual key 117, glyph 10) for the second. The pinned JUCE native menu builder drops unmodified Backspace and Delete and uses a key's character or numeric code for modified keys. This explains the difference from Halftrack's C++ shortcut registrations.

After correcting the two native delete keys and the measured menu wording, a fresh Halftrack capture on the same generated Arrangement contained 100 shortcut rows. Across the seven menus, 80 of the original 112 reference rows had identical titles and chords and 100 had matching chords. Create and Playback each matched all nine of their recorded rows. Both Delete entries now exported character 8, virtual key 51 and glyph 23 with their original modifier masks. Candidate capture SHA-256: `a55d490e313dc7a9a30ffee2ac99e56c96ec855333af4e8917e4c0ab4d5f2990`.

With the MIDI tool and Step Input menu actions in place, native inspection of the generated audio project found both commands disabled with the reference’s shortcut metadata. All 12 Options rows now matched, as did 27 titles and 29 chords of 30 in Edit. Candidate capture SHA-256: `d2265c9de909db0a5df7b6cec547d84e163a0a65eb9cd1a208d0280161a407d6`.

After exposing the system character viewer, all **60 observed chords** from Edit, Create, Playback and Options were present in their respective menus. Fifty-eight of these 60 also matched their exact titles. The remaining two are Group/Ungroup in the captured reference context and Group Tracks/Ungroup Tracks in the Halftrack opening context. The grouping labels depend on focus. Across all seven menus at this checkpoint, 83 rows matched title and chord, and 103 chords matched within the same menu. Capture SHA-256: `829fc0a7d4e7ce3770c22c06701555dcb7d079bbcf8a7481cc2a060e06c59549`. The real macOS character viewer opened from Halftrack’s search field and was dismissed using the generated fixture. [Track grouping](https://www.ableton.com/en/manual/mixing/#group-tracks)

At `cb8169e`, a native capture of the generated Arrangement matched 92 of the 112 reference shortcut rows exactly and 105 key combinations within the corresponding menu. Nine of the 14 Navigate rows matched exactly. Replacing only the product name in four File titles gave 96 exact rows. The strict count retains the original spelling. The comparison did not score enablement in different selection states. Candidate capture SHA-256: `5636aa72e4bc8e2b747afabd9e48aaa056c5ac813678e03162c2759889a8389a`.

### Repeat the comparison

1. Use the same view, focused pane, selection, playback and recording preferences in both applications. In each menu read the immediate items' name, `AXMenuItemCmdChar` and `AXMenuItemCmdModifiers`. Keep items with a nonempty shortcut character. These particular captures omit submenus, separators and every item without a shortcut.
2. Save each capture privately as UTF-8 with one row per line, in menu order. Each row holds menu, item, key character and decimal modifier mask separated by tabs. A literal Tab or Return is a valid key, and space is significant. AX bit 0 means Shift, bit 1 Option, bit 2 Control and bit 3 suppresses the usual Command modifier. Baseline capture SHA-256 values are `c604538aea257ba1c9d7dc98f359de9665a76afaba6b3aa0db05c570f5e2f432` (Edit, Create, View) and `dc441d14df1e80a69454637ebd4b88ccf3da48b5860fa383b8b2b48228a96040` (File, Playback, Navigate, Options).
3. To reproduce the source comparison above, identify each action in `getMenuForIndex` and follow its command ID into `registerMenuShortcuts`, or `syncRecordShortcuts` for the two recording keys. Context aliases such as Sample/Notes use the same command ID. Compare the action, key and modifiers within its menu. The 14 exclusions are enumerated in the table. [Menu implementation at the measured revision](https://github.com/jamescolasacco/halftrack/blob/ebfe0d4/src/MainComponent.cpp)
4. To compare **two actual application captures**, use the following command locally. It checks exact labels, shortcuts and order within each menu, including repeated keys, and returns 1 for differences or 2 for unreadable inputs. The JSON also returns the number of identical rows and shared chords in each menu, counting duplicates up to their frequency on both sides.

```sh
python3 scripts/compare_menu_shortcuts.py \
  --reference private/reference-edit-create-view.tsv private/reference-other.tsv \
  --candidate private/halftrack-edit-create-view.tsv private/halftrack-other.tsv
```

## Evidence by surface

| Surface | What is established | What needs direct comparison |
| --- | --- | --- |
| Opening project | An earlier 187-line reference Accessibility tree for an untitled Arrangement window contained transport, browser, Arrangement, device detail and status groups. The traversal was bounded in depth and number of children. | Shared project contents, selected object, open panels and restored preferences in both processes. A named element alone gives no bounds or pixels. |
| Layout and resize | Halftrack's baseline creates a 1440 × 900 window with a minimum size of 1100 × 720. Its tests cover hiding detail, stacking clip and device views, full-height browser and dragging the browser edge. | Compare the reference and Halftrack at the identical content origin, backing scale and viewport widths, including splitters, track widths, clipping and resize behavior. [Earlier layout research](window-layout-contract.md) |
| Type, icons and color | Halftrack's fonts and colors come from its own rendering code. | Glyph metrics, line baselines, icon footprints, control states, panel and selection colors under the same theme and display scale. |
| Mouse and keyboard | Halftrack has hit-test, drag, selection and focus-handler tests. The reference menu readings above establish exposed shortcuts in one context. | Perform the same physical clicks, drags, keystrokes and modifier combinations in both apps, starting with the same focus. Check the resulting focus, selection and undo step. |
| Arrangement | The reference tree identifies its track mixer panels, loop brace and Arrangement controls. Halftrack exercises timeline edits, scrolling and track geometry in its UI suite. | Compare timeline and header bounds, track heights, ruler and grid alignment, clip drawing and selection following actual pointer input. |
| Session | Halftrack has tests for launching clips, selecting scenes, keyboard navigation and mixer-strip width. | An equivalently populated Session grid in both apps, including empty cells, running and queued states, scene launch controls and meter placement. [Mixer research](mixer-sections-contract.md) |
| Clip and device detail | Halftrack implements selectors and stacked views. The baseline's default stacked device height is 268 pixels. Earlier static research identified 245 as a reference preference default; that value alone is not a measured panel height. | Paired window bounds for each mode, device control order and typography, focused MIDI notes, scaling and pointer edits. [Detail view](clip-view-contract.md) |
| Browser | Reference accessibility identifies its sidebar, filtering and preview controls. Halftrack has search, history and preview handlers. | Sidebar and content widths, row typography, filters and focus through typing, clearing a search, moving through results and toggling preview. [Browser research](browser-places-contract.md) |

These are baseline findings. Visual comparisons must record which areas were visible and which parts of the image were excluded, such as the application name. A cropped or idle view supplies evidence for that view and state only.

## Device View on the empty factory MIDI track

In separately opened factory Session and Arrangement workspaces, selecting the first MIDI track showed one plain Device Detail region. Neither accessibility tree exposed child controls. The background sampled RGB 54; the centred sample/instrument drop prompt sampled RGB 181. In the 1174-by-190 logical-point Arrangement region, its text occupied approximately x = 506 through 676 and y = 91 through 100, relative to the panel. Halftrack renders this surface from its real device state and routes Browser samples and external audio drops to the selected track.

Across two original factory windows the 892,240 physical pixels in the 1174 × 190-point empty Device View region matched. At 2×, its outer background sampled RGB 42. The rounded inner surface begins seven points from the left and one from the top and bottom. The first running Halftrack pass matched 874,036 of those pixels exactly. The refined rendering uses the measured insets and visible text bounds. The adjacent dotted strip displays MIDI input velocity.

In the 1710-point factory window the adjacent empty Info panel begins at x = 9. The face spans 231 points. Its 17-point title strip sampled RGB 70 and its empty body RGB 54. Both are inset one point vertically. The reference factory screenshot has no instructional placeholder while the pointer is away.

The reference lesson index had eight dark 260 × 40-point links on a 61-point pitch. Inside the 276-point dock they start at (4, 123) and end with a link at (4, 550). Halftrack uses the measured row placement for eight locally written lessons on available features, and scrolls the list in shorter windows. The wording and lesson topics differ.

### Device-chain input meter

On 12.2.1 the factory MIDI track shows 21 circles, each three logical points across and five points apart. Their x origin is 1 relative to Device Detail. The first y origin is 46 in the 190-point-high panel. They are RGB 24 on RGB 42. On a separate generated empty audio track, the same space instead shows two continuous two-point bars separated by one point. A click, a horizontal drag of 72 points, and a double-click at the dotted column left the entire idle Device Detail and its bounding rectangle unchanged. The release notes identify this strip as the chain input meter and describe its placement with Info View open and closed. [Release notes](https://www.ableton.com/en/release-notes/live-12/)

The installed ARM64 image used for this comparison has SHA-256 `b37cb738442bba7787457fe751b0e3f9fbdabc662d8d491d1d9aa46b120bd3fc`. The named MIDI meter callback at `0x101a7c9a0` enters `0x101a77384`. With generated note-on, release and reset events, the original held levels ran through 97, 97, 40, 0, 111, 0, 0. The separate attack peak stayed at 97 through the first two releases and reached 111 on the short note. The LED view at `0x10326b59c` paints from the bottom upwards. The neutral theme’s default active note colour resolves to RGB 255, 173, 86. LLVM disassembly and Unicorn 2.1.4 were used locally. All 128 input velocities were run through `0x10236e288` at 21 dots. The resulting 128 unsigned count bytes have SHA-256 `4c7acffc872a24a940330cfd0b8c89eab90c6932e0e172e7bb295c464078e0c2`. Velocity 0 lights nothing, 1 through 9 light one dot, 64 lights eleven, and 124 through 127 light all 21.

Halftrack's generated audio device verifies both overlapping controller notes and a written Arrangement note on an instrument-free track. A release, a short note between reads and an all-notes-off message take the actual processing path. Native timing of the independent peak hold dot, controller and per-note expression flashes, the stereo audio meter and metering before a populated device chain remain unpaired in Halftrack.

## Comparing the factory screenshot

Two separately launched factory sets were captured at a window size of 1710 × 1055 points at 2×. The app-content region excludes the macOS title bar. It contains 7,024,680 physical pixels. Both captures used Display P3. There is no resizing, shifting, tolerance or masking of the lesson text. The percentage describes this screenshot only; interaction and audio require separate tests.

| Compared area | Exact pixels at a686ec2 | Exact pixels at a71c097 | Compared pixels |
| --- | ---: | ---: | ---: |
| Window content | 1,708,136 | 5,198,113 | 7,024,680 |
| Session including mixer | 423,000 | 3,021,252 | 3,334,880 |
| Empty Device View | 76 | 888,825 | 892,240 |

To repeat on a Mac using your own paired images, build the comparator and pass regions as x, y, width and height in physical pixels from the top-left of the window capture.

```sh
swiftc -O scripts/compare_ui_captures.swift -o /tmp/halftrack-compare-ui
/tmp/halftrack-compare-ui original.png candidate.png content 0 56 3420 2054 session 638 122 2194 1520 devices 484 1658 2348 380
```

## Transport symbols

In the idle 19-point transport controls, the original Play mark has a 13-point horizontal extent and stands 15 points high. Its left edge is 3 points inside the control. Session Record has a 9-point outer diameter and a 7-point inner diameter. These measurements come from the separately captured 2× factory window. Halftrack draws both from geometric primitives.

## Switching the factory project to Arrangement

The View menu switched two generated factory projects from Session to Arrangement at 1710 × 1055 points, 2×. A second capture of the original opening Session matched the entire first content capture across all 7,024,680 pixels. In Arrangement, source a71c097 matched 2,241,003 of those pixels (31.902%). The central 1097 × 760-point workspace alone matched 61,734 of 3,334,880 (1.851%). The project contents, colors, and view toggle were controlled; this measurement includes every visible difference below the title bar.

The original ordinary track title bodies began at global y = 159, 247, 335 and 423 with 88-point spacing. Return titles began at y = 782 and 801. The generated project stores all four ordinary rows unfolded and both returns folded. Halftrack now initializes those layout properties when creating its built-in project. Saved user heights and fold states remain independently editable.

The generated original project stored an inactive loop starting at beat 8 with a length of 16 beats. Its running Arrangement displayed the two handles at bars 3 and 7. The Halftrack built-in project now initializes the matching inactive range.
