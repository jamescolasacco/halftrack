# Mac workspace geometry

The installed 12.2.1 ARM64 application exposed 498 accessibility elements for the generated audio project used in this comparison. The four captures used a 900-point-high window with the audio engine off. The browser, Arrangement, mixer and device detail were open. Measurements are in logical points relative to the top of the native content area. Raw window captures stay in local research artifacts.

| Window width | Tap x | Follow x | Play x | Punch In x | Draw x | Browser search x |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1280 | 53 | 438 | 557 | 818 | 999 | 50 |
| 1440 | 53 | 474 | 597 | 875 | 1123 | 50 |
| 1600 | 53 | 554 | 677 | 955 | 1283 | 50 |
| 1710 | 53 | 609 | 732 | 1010 | 1393 | 50 |

Tap measured 28 × 19 points. Play, Stop and Arrangement Record measured 19 × 19. Follow sits immediately before the position display. The loop start and length displays surround Punch In, Arrangement Loop and Punch Out. In the observed 100% zoom layout, the browser begins at (9, 33), its sidebar is 100 points wide, and its navigation buttons measure 19 × 21. Users can still resize Halftrack's browser.

The earlier Halftrack layout placed Tap at x = 8 without external sync, allocated 28 points to each playback button and put Follow after capture. There was no top-bar browser switch. The revised layout shares its controls, event handlers and command state between macOS, Windows and Linux. The top-bar symbols are drawn in C++. Two sampled grays were RGB (42, 42, 42) and (54, 54, 54). The idle transport symbols measured (181, 181, 181). These measurements were taken in the installed dark theme.

The regression exercises the actual resized editor and its browser switch. The full window, text rendering, filter pane, other themes, external sync layout and responsive breakpoints between the sampled widths still require paired measurement. Matching a control rectangle alone does not establish matching appearance or interaction.
