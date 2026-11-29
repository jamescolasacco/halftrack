# Window layout contract

Status: partial. These layout dimensions use the manual and static reading. The [Mac View menu comparison](clip-view-contract.md#installed-mac-view-menu) separately measures how the panel visibility changes.

## Evidence

- Live 12 manual, [Live Concepts](https://www.ableton.com/en/live-manual/12/live-concepts/), section 3.3, consulted 2026-10-24: the browser's menu offers to "expand the browser to full height".
- The reference's View builder adds Full Height Browser (`fhbr`, no shortcut) after the browser, groove pool, tuning pool and mod matrix items. Its song preference data keeps the setting off by default (static reading: `ASongPrefData::mpBrowserIsFullHeight`, default 0, in the constructor at 0x102455ec8).
- Live 12 manual, [Live Concepts](https://www.ableton.com/en/live-manual/12/live-concepts/), section 3.12, consulted 2026-10-24: the Clip View and Device View selectors, with triangle toggles that stack the two views, sit "to the left of the Mixer View toggle in the bottom-right corner of Live". The [keyboard shortcuts](https://www.ableton.com/en/live-manual/12/live-keyboard-shortcuts/) list Option-click on the view toggle for Toggle Device and Clip View, and a right-click on the Device View selector to see the list of devices on a track.
- Static reading of the same build: `TDetailViewUi` has separate selector and toggle handlers for each view (`OnClipDetailTabSelectorClicked`, `OnClipDetailToggleClicked`, and the Device View's), a splitter between the clip view and a device "breakout" view (`OnMainWindowClipSplitterDragged`, `OnMainWindowBreakoutViewEffectiveOpenChanged`), and its song preferences keep `mpDeviceBreakoutViewHeight`, 245 by default (constructor at 0x102455a08). The built-in default Set keeps each view's open state (`ViewStateMainWindowClipDetailOpen` off, `ViewStateMainWindowDeviceDetailOpen` on).
- The same builder adds `cdvx` (`ALiveApp::sMenuExpandClipDetailView`, Option+Cmd+E, a checkbox item) after Toggle Clip/Device View and before Hide/Show Detail View. The manual's [keyboard shortcuts](https://www.ableton.com/en/live-manual/12/live-keyboard-shortcuts/), consulted 2026-10-24, name it Toggle Full-Size Clip View (Cmd+Option+E on a Mac, Ctrl+Alt+E on Windows).

## Halftrack's behaviour

- **The detail view.** By default it spans the window under the browser, from the window's left edge; the browser and the Info View under it stand above it, beside the Arrangement or Session.
- **Full Height Browser.** View > Full Height Browser, kept with the preferences and off at first, runs the browser down beside the detail view instead, as Halftrack's layout used to be.
- **The browser's width.** Its right edge drags to resize it, from 220 pixels to the smaller of 640 and half the window, starting at 300.
- **Without the browser** the Info View keeps its corner beside the detail view, as before.
- **The corner's selectors.** The Clip View and Device View selectors sit at the right end of the status bar, left of the mixer view control. Each is lit while its view shows in the detail view.
  - A click shows its view alone, or hides the detail view while that view shows alone. The Clip View selector is greyed while there is no clip to show.
  - Option-click switches between the two views.
  - The triangle at each selector's left opens or closes its view, leaving the other as it is. With both open, the views stack: the device view runs under the clip view at its usual height, at most half the detail view.
  - A right-click on the Device View selector lists the devices of the chain the device view shows, and choosing one shows it selected.
- **Expand Clip View.** View > Expand Clip View or Cmd/Ctrl+Option+E gives the clip view the whole height while it shows, the Arrangement or Session hidden and the browser beside it. Pressed again, it gives the height back. Chosen while the clip view is hidden, it shows the clip view full size. It lasts while the window is open.

## Not yet

- The reference's browser menu, from which it also offers Full Height Browser.
- Dragging the boundary between stacked views; the device view keeps Halftrack's height of 268 pixels.

## Evidence in Halftrack

The UI suite checks that the detail view spans under the browser at first, that View > Full Height Browser runs the browser down beside it and back, and that the browser's edge drags it wider and past both limits. It checks that Cmd/Ctrl+Option+E gives the clip view the whole height, hiding the Arrangement, and gives it back. It checks that the selectors sit left of the mixer view control and light with their views, that a click on the lit one hides the detail view and the other shows its view, that Option-click switches between them, and that the Device View selector's list shows a device selected. It checks that the Device View selector's triangle stacks the device view under the clip view, that the Clip View's triangle closes and reopens the clip view above it, and that a click on a selector shows its view alone. `tests/PreferencesTests.cpp` reads and writes the preferences file, which now holds the setting.

## Opening the factory Session MIDI editor

In version 12.2.1 of the macOS reference application, a pointer double-click in the first blank MIDI slot opened a stopped, untitled one-bar clip. The track kept its displayed name, 1-MIDI. Its editor displayed Clip as the heading. Both applications were measured at the same screen position using generated projects.

At a window width of 1,710 points, its Clip Detail accessibility group occupied x249 through x1416. The first 170 points held the clip properties. The original Session view ended nine points above Clip Detail. Across window heights of 750, 800, 850, 900, 950, 1,000 and 1,055 points, the editor stayed 448 points high. Its top moved from y304 to y609 while its lower edge followed the window. The full-size editor, audio editor and user-resized divider are separate states.

The former Halftrack build opened the clip editor 99 points too high at the tallest size and displayed a generated clip name in both the track header and the slot. The two full-window captures immediately after the double-click matched in 3,328,242 of 7,024,680 content pixels. The original clip-properties layout and its note editor remain separate reconstruction work.

After matching the initial dock height and keeping the clip untitled, the two windows matched in 3,911,072 of 7,024,680 content pixels (55.68%). The Session rectangle, and the top, bottom and right edges of the editor, matched at all seven sizes. Its inspector still occupied substantially more width, and its new clip implicitly armed the first MIDI track where the reference kept that track disarmed.
