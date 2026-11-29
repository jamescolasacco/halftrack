# Track heights and optimizing the view

Status: partial, ARR-001.

The reference's manual describes:

- dragging the split line below a track to adjust its height, and holding Alt (Win) / Option (Mac) to resize all tracks at once;
- Alt/Option + and Alt/Option - to resize a track;
- Alt/Option with the mouse wheel in a track's lane to zoom it vertically;
- Optimize Height (H) and Optimize Width (W), which fit all tracks into the Arrangement's height or its length into its width.

## Behaviour

- **The model.** `Session::setTrackHeight (trackId, pixels)` sets a track's Arrangement height, 20 to 600 pixels, or 0 for the default (72). `TrackInfo::height` holds it. It is saved with the project as a track property, outside the undo history and not marked as an unsaved change, and it moves with its track.
- **Dragging.** The split line (the bottom 4 pixels of an Arrangement track header) drags the track's height, showing the resize cursor. With Option (Alt elsewhere) held, every track takes the dragged height.
- **Keys and wheel.** Option/Alt + and - scale every selected track by 1.25, each from its own height, as the reference's Adjust Height of Selected Tracks keys do (manual section 42.16, consulted 2026-10-25). Option/Alt with the mouse wheel over a track's lane scales that track by 1.12 a step.
- **Optimize Height (H).** It gives every track an equal height that fills the view's height, after any group, take and automation lanes. Pressed again, it restores the heights from before.
- **Optimize Width (W).** It fits the Arrangement's length into the view, as Fit does. Pressed again, it restores the zoom and scroll from before.
- **Folding.** The manual: unfold a track with the button next to its name, the selected tracks with U, and all tracks by Alt/Option-clicking the button or with Alt+U / Option+U.
  - In Halftrack, each Arrangement header has a fold triangle; folding shows only the 19-pixel header strip and hides the track's take and automation lanes. Option/Alt-clicking it folds or unfolds every track.
  - U folds or unfolds the selected tracks, and Option/Alt+U every track. Both follow the selected track's state.
  - `Session::setTrackFolded` saves the fold like the height, outside undo.

## Evidence

- The track order suite checks refusals outside 20-600 pixels or for no track, a 140-pixel height that is neither an undo step nor an unsaved change, the height moving with its track, saving and reopening, and 0 restoring the default. It also checks a fold, outside undo, saved and reopened.
- The UI suite checks:
  - a 40-pixel split-line drag on one track, and an Option/Alt drag giving every track the height;
  - Option/Alt + and -, on one selected track and on two;
  - H fitting every track into the view and H again restoring the heights;
  - W and W again restoring the zoom;
  - the triangle folding a track to its strip, U unfolding it, and Option/Alt+U folding and unfolding every track.

## Not yet covered

- The reference's exact resize steps, minimum height and how controls collapse in short tracks.
- Optimize states saved with the project.

## Installed Mac Arrangement headers

At window widths of 1,280, 1,440, 1,600 and 1,710 logical pixels, the generated set kept the same 94-pixel title column and 197-pixel mixer column. At 1,280 and 1,710 the header began at window x=695 and x=1,125 respectively. Resizing put the entire 430-pixel difference into the timeline. The title filled the lane vertically, stopping two pixels before the next lane.

The unfolded audio title was 35 pixels tall in its 37-pixel lane. Its label occupied (18, 2, 74, 13) within the header. The activator, solo and arm began at x=173, 223 and 248 on the first line. Volume and pan began at x=173 and 223 on the second. Both lines used 15-pixel controls on a 17-pixel pitch. The audio output chooser began at x=97. Routing inputs were clipped above the short row. The set's two folded returns and folded Main each had a 17-pixel title on a 19-pixel pitch. These were measured saved set dimensions. A different set's default unfolded height has not been established.

Halftrack preserves an explicit saved track height and uses 72 pixels for an unspecified unfolded height. Folded headers now use the observed 19-pixel pitch. The same width drives the ruler, clip grid, hit tests and right-hand track rows. Track nesting takes space from the title column. The arrangement's output chooser uses the mixer routing action and currently combines destination and channel selection.


The short generated set's tracks occupied 170 pixels of viewport height. The ordinary track started at the top. A gap separated it from the returns and Main at the bottom. Halftrack distributes spare viewport height into the gap before the returns. Tracks, take lanes and automation lanes keep their stored heights when the window grows or shrinks. Once the tracks exceed the available height, the gap closes and Main follows the final lane in the scrollable canvas. A scroll test against a large original set remains open.

The compact Main header reuses the Session master and cue faders, hardware destination and channel meter bindings. Its disclosure opens the cue destination. Main pan automation, native collapsed routing submenus, the exact size of an expanded Main header and the display of sends on tall headers still need comparison.

## Ruler controls

In the two captured windows the Set Locator button began three pixels inside the header boundary, three below the ruler top. Its 31 by 15 pixel box sat above two 15 by 15 navigation arrows at x=3 and 19, y=21. Automation Mode and Lock Envelopes occupied 25 by 15 pixel boxes at x=43 and 70 on the first line. Halftrack positions all five controls relative to the same timeline boundary, including after browser and window resizing. Set adds a locator at the playhead and changes to Del at a locator. The automation and envelope lock buttons change their existing editing settings. The button glyphs are drawn locally.
