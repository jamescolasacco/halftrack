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

### Repeat the comparison

1. Use the same view, focused pane, selection, playback and recording preferences in both applications. In each menu read the immediate items' name, `AXMenuItemCmdChar` and `AXMenuItemCmdModifiers`. Keep items with a nonempty shortcut character. These particular captures omit submenus, separators and every item without a shortcut.
2. Save each capture privately as UTF-8 with one row per line, in menu order. Each row holds menu, item, key character and decimal modifier mask separated by tabs. A literal Tab or Return is a valid key, and space is significant. AX bit 0 means Shift, bit 1 Option, bit 2 Control and bit 3 suppresses the usual Command modifier. Baseline capture SHA-256 values are `c604538aea257ba1c9d7dc98f359de9665a76afaba6b3aa0db05c570f5e2f432` (Edit, Create, View) and `dc441d14df1e80a69454637ebd4b88ccf3da48b5860fa383b8b2b48228a96040` (File, Playback, Navigate, Options).
3. To reproduce the source comparison above, identify each action in `getMenuForIndex` and follow its command ID into `registerMenuShortcuts`, or `syncRecordShortcuts` for the two recording keys. Context aliases such as Sample/Notes use the same command ID. Compare the action, key and modifiers within its menu. The 14 exclusions are enumerated in the table. [Menu implementation at the measured revision](https://github.com/jamescolasacco/halftrack/blob/ebfe0d4/src/MainComponent.cpp)
4. To compare **two actual application captures**, use the following command locally. It checks exact labels, shortcuts and order within each menu, including repeated keys, and returns 1 for differences or 2 for unreadable inputs. The table above is the source comparison. Output from a paired application run should be reported separately.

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
