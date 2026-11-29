# Mac workspace geometry

The installed 12.2.1 ARM64 application exposed 498 accessibility elements for the generated audio project used in this comparison. The initial four captures and sixteen intermediate reference widths used a 900-point-high window with the audio engine off. The browser, Arrangement, mixer and device detail were open. Measurements are in logical points relative to the top of the native content area. Raw window captures stay in local research artifacts.

| Window width | Tap x | Follow x | Play x | Punch In x | Draw x | Browser search x |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1280 | 53 | 438 | 557 | 818 | 999 | 50 |
| 1440 | 53 | 474 | 597 | 875 | 1123 | 50 |
| 1600 | 53 | 554 | 677 | 955 | 1283 | 50 |
| 1710 | 53 | 609 | 732 | 1010 | 1393 | 50 |

Tap measured 28 × 19 points. Play, Stop and Arrangement Record measured 19 × 19. Follow sits immediately before the position display. The loop start and length displays surround Punch In, Arrangement Loop and Punch Out. In the observed 100% zoom layout, the browser begins at (9, 33), its sidebar is 100 points wide, and its navigation buttons measure 19 × 21. Users can still resize Halftrack's browser.

The earlier Halftrack layout placed Tap at x = 8 without external sync, allocated 28 points to each playback button and put Follow after capture. There was no top-bar browser switch. The revised layout shares its controls, event handlers and command state between macOS, Windows and Linux. The top-bar symbols are drawn in C++. Two sampled grays were RGB (42, 42, 42) and (54, 54, 54). The idle transport symbols measured (181, 181, 181). These measurements were taken in the installed dark theme.

Six paired native windows used widths 1100, 1280, 1320, 1440, 1600 and 1710 at a height of 900. Both applications opened an independently generated audio project containing the same waveform. With the origin fixed at the same screen position, macOS reported equal x, y, width and height for each of the following 25 controls at every width (150 of 150 rectangle comparisons):

- Tap, both phase nudges, metronome, metronome settings and global quantization.
- Scale activation, root and scale name.
- Follow, Play, Stop and Arrangement Record.
- Arrangement Overdub, Automation Arm, Re-Enable Automation, Capture MIDI and Session Record.
- Punch In, Loop and Punch Out.
- Draw, Computer MIDI Keyboard, Key Map and MIDI Map.

The source-level regression also exercises nine widths and clicks the browser switch. These checks cover geometry at 100% zoom. Fonts, glyph pixels, visual states, other themes, external sync and the rest of the workspace still require paired checks. The reference project had two returns and its Arrangement mixer visible. The first candidate fixture had one audio track and its Arrangement mixer hidden. Whole-window screenshot similarity would mix those differences with rendering errors.

## Secondary window

At the default 990 × 675 content size, the native Control region measured (8, 0, 918, 19). The timing group begins at x = 8, Follow at 393, Play at 506, Punch In at 683 and Draw Mode at 758. The two view selectors occupy (941, 1, 19, 17) and (960, 1, 20, 17). A separate native Halftrack window opened a generated project for comparison. With each content origin subtracted, all 31 compared rectangles matched. These comprise 28 individual working controls and fields, the Control region and both view selectors. The Mac interaction suite also checks the 50 × 19 CPU readout footprint. Its value uses the existing engine-load measurement. The reference exposes bar/beat and meter digits to accessibility separately; Halftrack exposes composite editable fields. The CPU options, overload notification and MIDI activity indicators still differ. [CPU display behavior](https://help.ableton.com/hc/en-us/articles/360019151379-Live-s-CPU-Meter)

Across all six widths, Detail began at native content (242, 646), with a 190-point height. The 224-point Info View occupies the same bottom row. Browser bottom to device top measured eight points. In the observed audio-off state the status action uses a (231, 105, 67) background. It opens the audio device settings. The measurement came from an existing generated work set with Info and Device visible and Full Height Browser disabled.

With the Arrangement mixer open, the reference's selected plain audio track has a flat (54, 54, 54) empty device surface, centered drop text and no device children reported by macOS. Halftrack presents this state, accepts a browser effect drop over the entire surface, displays the inserted device and restores the drop area on undo. A right-click keeps the existing device insertion menu available. Populated chains and other mixer configurations still need visual comparison.

### Native width allocation

The ARM64 transport resize path at 0x1032d6924 calls the width allocator at 0x1032dac8c. The responsive group registration at 0x1032d8568 defines six horizontal allowances. Four groups yield up to 13 points each and two groups yield up to four. The allocator consumes one point from each group with slack per round. This accounts for the intermediate 120-, 121- and 122-point Follow-to-Play distances. On odd widths, the centered transport rounds the half-point upward. Halftrack computes these group widths independently from the available space.

A fresh native capture covered 171 widths across the transitions. At 1,234 points the loop time fields appear, at 1,252 the position fields widen and at 1,300 the compact timing group expands. The regular six-way compression finishes at 1,360. The Transport starts moving off its minimum position at 1,433. These widths refer to the measured primary Mac setup with 100% zoom. The native regression includes both sides of the transitions and intermediate round boundaries.

A request for a 160 × 120 native main window settled at 800 × 640 logical points in the original. Halftrack previously constrained requests to 1100 × 720. The Mac comparison uses the actual constrained frame. Toolbar widths below 1030 and small-screen editing surfaces require additional checks.

In a paired run with one audio track, two returns and the mixer open, macOS reported 1,654 comparable control rectangles over 171 distinct requested widths. The older build matched 1,367. The new width allocation matched 1,646 before changing the window limit and 1,654 afterward. The 800 × 640 minimum includes the title bar. The test adds the native frame to the editor size before comparing it. Only ten named controls were included in this sweep, with the alternate narrow looping group excluded when its identifier changes. The separate six-width sweep covers a wider set of controls.

Two more native secondary-window captures used content widths of 1280 and 1440 points at the same 675-point height. At each width 28 corresponding controls and the Control region agreed in x, y, width and height. Combined with the default size, 89 of 89 compared native rectangles matched. The workspace selectors were included in the 990-point capture only. The secondary layout reuses the primary six-group spacing with a 45-point offset for its absent browser section. Its CPU meter was 58 points wide at both larger sizes. Neither the original project nor its final window/layout state changed during capture.

## Sample-rate readout

On the generated Arrangement with no audio device, the primary 50 × 19-point field reported **44.1 kHz**. Its 30 × 19-point compact form reported **44.1**. The secondary window independently used those two forms at its own measured widths. Pressing the field in either window opened Settings on the Audio page. With the devices unset, the page exposed driver and device choices and omitted its sample-rate selector. A physical right-click and the accessibility context-menu action on the primary field left the workspace visible. The original one-window title, bounds and regions were restored after these checks.

Halftrack keeps the last negotiated rate even after closing the device. The first device-free run displays 44.1 kHz. Both readouts use the same numeric rate, so widening one window immediately restores its units independently of the other. The generated-driver test negotiated 96 kHz, closed the device, and read the same 96 kHz in a newly opened device-free session, with its project still clean. Native Mac inspection separately confirmed both visible button names and the secondary settings action.
