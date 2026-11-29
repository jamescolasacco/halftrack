# Browser Places contract

Status: partial. This follows the reference's manual and static menu research. No reference output was measured.

## Evidence

- Live 12 manual, [Working with the Browser](https://www.ableton.com/en/live-manual/12/working-with-the-browser/), consulted 2026-10-24:
  - The sidebar has three sections in this order: Collections, Library and Places.
  - Places lists Packs, the User Library, the Current Project and the user folders, with Add Folder... last. Splice, Cloud and Push sit there too when their services are on.
  - A folder joins Places through Add Folder, or by being dragged into Places from Finder or Explorer. Live then scans it, with a spinning wheel beside the Places label until the scan is done.
  - A folder that has moved, been renamed or is on a disconnected drive shows greyed. Its context menu offers Locate Folder, and Remove from Sidebar takes any folder out of Places without deleting it.
  - The Current Project shows the files of the open project; an unsaved project's files are in a temporary location. Its context menu offers Show in Finder (Show in Explorer on Windows).
  - The User Library holds saved presets, defaults, clips, grooves and samples.
- The reference's File menu builder, read statically for the [menu bar contract](main-menu-contract.md), adds Add Folder to Browser (`af2b`, no shortcut) after Install Pack, in the same group.
- Symbol names in the reference binary (12.2.1, arm64, read with `strings`) include a Locate command for user folders, a sidebar delegate's `AddFolders` and `OnDrop`, and a user-folder model. These agree with the manual; their behaviour was not read further.

## Halftrack's behaviour

- **Sidebar.** The browser's sidebar shows COLLECTIONS, then LIBRARY (All, Instruments, Audio Effects, MIDI Effects, Plug-Ins, Samples, Grooves, Templates), then PLACES: Packs, User Library, Current Project, each user folder in the order added, and Add Folder.... It scrolls when its rows are taller than the browser.
- **Browsing a place.** Clicking a place lists its folder as Samples lists a folder: folders, audio files, which open, preview, import and take collections as they do there, and projects, which open ([backups contract](backups-contract.md#halftracks-behaviour)). The title row names the place. Its folders open in place, as the [folder tree](#the-folder-tree-2026-10-24) below describes, and Left at the top goes no higher than the place. A search looks through the place and every folder in it, from the [browser index](browser-index-contract.md). Samples keeps its own folder: leaving a place for another row returns Samples to the folder it was left at.
- **User Library.** The User Library's own folder.
- **Current Project.** The project's media folder: `<name> Assets` beside a saved project, or the unsaved project's temporary one. Its Backup folder holds the project's [backups](backups-contract.md). It is listed again after a recording, a save or another project. Before the project has any media it says so. Its menu has Show in Finder (Show in Explorer elsewhere).
- **Adding a folder.** File > Add Folder to Browser... and the sidebar's Add Folder... choose a folder. Folders dropped on the browser are added too. A folder joins Places last and opens; a folder already there just opens. Places are kept with the preferences, as absolute paths, and a preferences reset keeps them.
- **Missing folders.** A folder that is not where it was shows greyed. Its menu offers Locate Folder..., which points the place at the folder chosen, and Remove from Sidebar.
- **Removing a folder.** Remove from Sidebar takes the folder out of Places and leaves it on disk. If it was showing, the browser returns to Samples.
- **Show in Browser.** A clip's or slot's Show in Browser opens the place that holds its file, looking in the Current Project first, then the user folders and the User Library. Any other file opens in Samples, as before. Either way the folder is listed afresh and the file selected.
- **Scanning.** While a place's folder is being indexed, a wheel turns beside the PLACES label.

## The folder tree (2026-10-24)

The reference's manual: Pack folders "can be unfolded to reveal the included Pack contents", and Left and Right "close and open folders"; holding Cmd while opening a folder keeps the others open, which otherwise close ([Working with the Browser](https://www.ableton.com/en/live-manual/12/working-with-the-browser/), sections 4.7.1 and 4.8, consulted 2026-10-24). Halftrack's file lists, in Samples and the places, do the same:
- **Opening.** A folder opens in place, its items listed under it, indented, with a triangle showing whether it is open. A click on the triangle, a double-click, Return or Right opens it. Opening a folder closes the others outside it, unless Cmd is held. Each open folder is read on a worker of its own, as the listed folder is.
- **Keys.** Right on an open folder goes to its first item, and on a sound previews it. Left closes an open folder, and on an item goes to the folder holding it. At the top, Left moves out to the sidebar, as the manual's arrows "move between the sidebar and content pane": there Up and Down show the row above or below, through the collections, the Library and Places (Add Folder left to clicks, a missing User Library skipped), and Right or Return move back to the list, its first row selected. The Up button goes up a folder in Samples, the folder left showing open in its parent.
- **Search.** Results are a flat list, as before. Opening a folder found by a search clears it and shows the folder open in the tree.
- **Show in Browser.** The folders down to the file open, with the file selected.

## All (2026-10-24)

All opens the library. It groups instruments, audio effects, MIDI effects, plug-ins, grooves and templates with their presets, followed by indexed file types. The search field and Content tags narrow this result set. See Content filtering in All below for the index scope and supported tags. [Working with the Browser](https://www.ableton.com/en/live-manual/12/working-with-the-browser/)

## Dragging (2026-10-24)

The reference's manual: devices can be dragged "into tracks or drop areas in the Session and Arrangement Views, or into the Device View", and presets onto a track's title bar or device chain ([Working with Instruments and Effects](https://www.ableton.com/en/live-manual/12/working-with-instruments-and-effects/), sections 23.2 and 23.2.3, consulted 2026-10-24). Halftrack's browser items drag out:
- **Sounds** land where they are dropped, as files dropped from the desktop do: on an Arrangement track at the time under the pointer, or in a Session slot.
- **Devices, presets and plug-ins** go onto the Arrangement track or Session column under the pointer, or onto the chain the device view shows, as a double-click would put them on the selected track. Dropped below the Arrangement's tracks, a device gets a new track of its own. Dropped over a device of its type in the device view, it takes that device's place in one undo step, as the manual's presets do ([Hot-Swap](presets-contract.md#hot-swap-2026-10-24)).
- **Grooves** dropped on a MIDI clip, in the Arrangement or a Session slot, join the Groove Pool and groove the clip, as the reference's manual describes: grooves dragged "directly onto clips in your Set" apply to them ([Using Grooves](https://www.ableton.com/en/live-manual/12/using-grooves/), section 14, consulted 2026-10-24). Dropped anywhere else, they join the pool alone.
- **Anything with a collection key** dropped on a collection in the sidebar joins it.
- Dragging a sound over the Arrangement highlights it, as a desktop file does.

Not yet: grooves on audio clips, and dragging several browser items at once.

### Drop areas and several sounds (2026-10-24)

The reference's manual:
- Section 6.1: instruments and devices dragged into the Mixer Drop Area underneath the Arrangement's tracks add new tracks. Instruments and MIDI effects make a MIDI track; audio effects make an audio track.
- Section 7.4: several clips dragged into the Set go "in one track; vertically in the Session View or horizontally in the Arrangement View". Holding Cmd (Mac) or Ctrl (Windows) before dropping lays them out in several tracks instead, for audio or MIDI files.

Both pages were consulted 2026-10-24. A user forum report names the Session's empty area right of its tracks "Drop Files and Devices Here", the area where dropped tracks are made ([Ableton forum](https://forum.ableton.com/viewtopic.php?p=855961)).

- **Drop areas.** The Session has a drop area over the clip slots between the ordinary tracks and the docked returns and Main. The Arrangement has one under its headers, below the last track. Each is labelled Drop Files and Devices Here. In the Session, a device dropped on any part of a track's column (title, slots, stop button or mixer strip) goes onto that track; in the drop area, it gets a new track as below the Arrangement's tracks. Sounds dropped in the Session's drop area go into a new audio track from the scene under the pointer. A device dropped on a strip of the Arrangement's mixer goes onto its track, and past the strips it gets a new track.
- **Several sounds** go in name order. In the Arrangement they go end to end on the track under the pointer, from the time there; in the Session they go down the track from the slot, adding scenes as needed. With Cmd/Ctrl held as they drop, they go one to a track instead: in the Arrangement into the next empty audio tracks, each at the drop's time; in the Session along the audio tracks from the slot's, new audio tracks made after the last used when they run out. Create > Import File... with several files lays them out at the insert marker the same way, without the modifier. Each drop is one undo step.
- **Not yet:** MIDI files dropped on a track. Halftrack imports them only from Create > Import File..., into new MIDI tracks.

The UI suite checks:
- that two sounds dropped on an Arrangement track go end to end in name order, and one undo takes them back;
- that with Cmd/Ctrl they go one to a track at the same time, in the Arrangement and along a Session scene;
- that two sounds dropped in the Session's drop area make a new audio track, down it;
- that a device dropped there gets a new track, and one dropped on a column's title joins that track.

## History (2026-10-24)

The reference's manual: the arrow buttons left of the search bar, Browse Back and Browse Forward, go back and forward through the browser's previous searches and navigation, also with Cmd+[ and Cmd+] ([Working with the Browser](https://www.ableton.com/en/live-manual/12/working-with-the-browser/), section 4.3, consulted 2026-10-24). Halftrack's browser has the two arrows and keys. A state is the category, collection or place shown, its listed and open folders, and the search. One joins the history when the browser leaves it for another category or folder or settles on one, and a search when Return is pressed or the field is left. Stepping back and forward restores a state; a new state drops the ones ahead, and the history keeps the last 100.

## Not yet

- Places are indexed when opened, not all in the background as the reference scans every added folder.
- Splice, Cloud and Push.
- Dragging a folder from the browser's list into Places, and reordering or renaming places.
- The reference's Current Project also lists the project's Live Sets and saved presets; Halftrack lists its media.
- Watching folders for changes.

See [open questions](../open-questions.md) for the defaults taken where the manual is silent.

## Evidence in Halftrack

`tests/PreferencesTests.cpp` reads user folders back in order, a missing one too, refuses a relative or repeated folder, keeps them through a reset, and finds the added folder in the next Session. `tests/PersistenceTests.cpp` checks the project's media folder before and after a save and through Save a Copy.

The UI suite checks:
- All, first in the Library, listing every label's items under their headings, instruments first, and a search there finding the Saturator and nothing that does not match;
- a device row dragging as its device; dropped on a track's lane, in the device view, over a device there (taking its place) and below the tracks (a new track); a sound dropped on a lane importing there; and an item dropped on a collection joining it;
- Browse Back left of the search bar, offered after moving about; Back returning to a search, Cmd+[ going back before it and to an earlier category, Cmd+] going forward, and a new category dropping the states ahead;
- the folder tree: Right opening a folder in place with its items indented under it, Right going into it, Left going back and closing it, opening another closing the first unless Cmd is held, a double-click closing a folder, Left at the top moving out rather than up, and Up going up a folder with the one left showing open;
- the sidebar's Down and Up showing the rows below and above, running on from the Library into Places, and Right moving to the list with its first row selected;
- the sidebar's order: Packs, the User Library, the Current Project, then Add Folder, after the Library;
- the User Library listing its folders without Choose Folder, a folder in it opening in place, Left going to it, closing it and going no higher than the place, and Samples returning to its own folder afterwards;
- that the File menu offers Add Folder to Browser after Install Pack;
- that adding a folder keeps it in the preferences and opens it, named for its folder, and that a search looks through its folders;
- that adding a folder already in Places opens it without adding it again, and that clicking a place opens it;
- a moved folder greyed, its menu offering Locate Folder and Remove from Sidebar, Locate Folder following it, and removal leaving it on disk;
- a folder dropped on the browser joining Places;
- the Current Project listing the project's media folder, and Show in Browser finding a project file there, selected, with Show in Finder in its menu.

## Sounds

In the installed Mac application the Sounds label follows All. The library assigns instrument presets and racks to this category. Halftrack lists available native instrument, rack and scanned instrument plug-in presets from the user library, sorted by name, searchable and loadable into a MIDI track. The reference’s sound-tag filters and factory content are separate outstanding comparisons. [Browser library labels](https://www.ableton.com/en/live-manual/12/working-with-the-browser/#library)

### Collection rows

A generated Mac project showed five collection markers at local x=9. Their 7-point squares started 19 points apart. With the other two hidden, the All highlight began 152 points below the sidebar origin and occupied the next 18 points. Its measured fill was RGB 99, 126, 134 on RGB 54, 54, 54. The native capture also supplied the five visible marker colours. The two hidden colours still lack a visual measurement.

Edit exposes a visibility switch per label. Assigning a hidden, previously empty label reveals it. Removing the last assignment leaves the label visible. Browser result rows show up to three assigned colours. [Collections](https://www.ableton.com/en/live-manual/12/working-with-the-browser/#collections)

## Content filtering in All

The generated macOS 12.2.1 factory workspace had a 219 × 21-point search field at (50, 100). The filter toggle began at (274, 102) and measured 19 × 17. Its options button began at (296, 103) and measured 11 × 15. The Content group started at (111, 123), with a 19-point heading and 13-point tags. Rows wrap at 16-point intervals. The capture contained ten content types. A second local browser state showed five. A plain click on Device followed by Preset replaced the selection, and a second click cleared it. The filter options opened a menu of groups. Removing and restoring Content from this menu removed and restored that group. The generated project returned to its original window and filter state.

Halftrack opens All with its Content group expanded. It offers Device, Groove, MIDI Clip, Preset, Sample and Set when indexed files or category rows of those kinds match the text. Command-click on macOS or Control-click on Windows/Linux combines types within Content. Hiding the view or folding Content keeps the active selection. Browser Back and Forward restore the tag combination and the selected All item when it still exists. The menu can show or hide Content and restore its default visibility. [Filter groups and modifiers](https://www.ableton.com/en/manual/working-with-the-browser/#filters-and-tags)

All includes the configured User Library and the active browser folder, even when either is the only one configured. A file under both appears once. A template presents its template-open operation. A worker validates saved MIDI clips using the ordinary clip reader. All also includes user-library presets and templates, installed devices and the groove library. File results currently have a 200-item cap per kind. Opening a filtered MIDI clip inserts it into the target MIDI track or creates a suitable track. Opening a project still uses the existing project-open flow.

Other filter groups, custom tags, tag editing, automatic tags, quick tags and saved filter labels remain unimplemented. The reference also lists Image, MIDI File, MIDI Tool and Tuning where available. Audio-only saved clips are distinct from raw samples. Halftrack currently omits them from Content. Browser labels other than All retain their existing search and category behavior.

## All results in the factory browser

In a generated 12.2.1 factory project at 1710 × 1055 macOS points, the results outline was 199 points wide. Its Name header was 19 points high. The first row began directly below it, and 19 points separated consecutive row tops. The header background was `#464646`, the list background was `#363636`, and text reached `#b5b5b5`. Name-text ink began four points from the left edge of the header and row-label ink began 38 points from the list’s left edge. The native accessibility tree used the displayed name of each item. The leading rows were alphabetized devices without category headings. The manual describes the device-first ordering of All. Keyword searches can show mixed kinds of files. [Browser manual](https://www.ableton.com/en/live-manual/12/working-with-the-browser/) · [Browser and tags FAQ](https://help.ableton.com/hc/en-us/articles/11425042663708-Browser-and-Tags-in-Live-12-FAQ)

Halftrack backs each row with a real item and uses the catalog available on the machine. With the supported stock catalog, two available Content tags occupy one row, placing Name 32 points higher than in the measured reference’s three-row filter panel. Both headers start two points below their filters. Name occupies a 168-point activation area inside the 199-point header, two points from the left. The ascending indicator occupied seven horizontal by roughly six vertical points in the measured header. An independent macOS accessibility action on Name changed the first actual Halftrack result from Align Delay to Wavetable, then restored Align Delay on a second press. The interaction test also verifies that resorting retains the selected result. The installed reference also exposes Content Options, Assigned Tags, preview status, and preset-disclosure controls. These remain separate from the Name-column comparison.

Both applications opened the actual Align Delay device as their first visible result. After aligning the matching row origins, 13,989 of 15,124 physical pixels matched in the 199 × 19 point header, including 876 of 912 in the ascending-indicator region. The first result matched 12,980 of 15,124 pixels. Differences include font rendering, the device glyph and disclosure, the Content Options control, and the scrollbar gutter.

The reference exposed separate MIDI File and MIDI Clip filters. The MIDI File control measured 48 × 13 points. In Halftrack, the All browser indexes .mid and .midi files in registered search roots and imports their events into the project through the existing drop and keyboard actions. Session validates the whole group of files and destination rows before adding a track or scene. With no scenes, keyboard activation creates the first row. At the 256-scene limit, a drop that needs more rows leaves the project untouched. Browser Back and Forward retain the MIDI File flag and the selected path during the session. [Standard MIDI file workflow](https://www.ableton.com/en/live-manual/12/managing-files-and-sets/#midi-files)

### All result text position

At 100% interface scale on a 2× macOS display, the thirteen shared, fully visible device names began at the same horizontal ink position in the two factory windows. Before the correction, Halftrack’s median top edge was one logical point lower and its median bottom edge 1.5 points lower. Word widths differed in both directions. “Audio Effect Rack” was 86 points wide in both windows, while “Align Delay” measured 53.5 points in the reference and 56 in Halftrack.

Halftrack raises only the result label by one point. The same renderer and font draw devices and files. Two fresh Halftrack window captures verified the change against the generated reference window. Each label was aligned to its own accessible row, with the icon and scrollbar excluded. At a channel intensity threshold of 100 on the neutral row background, the total intersection of the ink pixels divided by their union rose from 0.246 to 0.435 across the thirteen names. All 38 visible result rectangles were identical before and after.

A separate check used eight generated project templates named for words outside the thirteen shared rows. Both builds listed the same templates under the Set filter. Their combined ink overlap rose from 0.289 to 0.541. All eight improved and their median top-edge difference fell from one point to zero. Their eight pointer and selection rectangles stayed in place. The candidates still differ in individual letter shapes. The source retains its platform font.
