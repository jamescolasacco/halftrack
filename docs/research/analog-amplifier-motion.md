# First amplifier level and pan automation

The installed 12.2.1 ARM64 Analog component had SHA-256 `91e72fa0e582db6540343251174951f425028f1d74e660b6ceb5ec8d068250f7`. The constructor at `0x3c194` derives the control interval from sample rate. The amplitude processor at `0x3c8a0` consumes the physical controls and produces stereo samples. These measurements cover the enabled first amplifier, neutral modulation and the route from its first filter. The settled source, filter and gain comparisons use the same four-bar project as the [single-note comparison](analog-paired-sine.md).

## Isolated component

Unicorn 2.1.4 ran the original instructions with generated unit input and envelope. Four sample rates (32, 44.1, 48 and 96 kHz) were tested under regular and irregular buffer sizes. Tests warmed the initial stereo gains before delivering changes. The program changed level and pan together, replaced targets in flight and changed them during a disabled interval. All 81,336 frames matched the C++ clock bit for bit on macOS ARM64. Interleaved little-endian output words had SHA-256 `0d83413fef113f42b15514f76a39fe6721bd2959334976aef60f34d2e0f56e96`. Independent cold-module captures showed an initial fade from silence. The scheduling of a newly assigned physical voice in the application is still unknown, so Halftrack keeps its current fresh-note onset.

The interval in frames is the integer part of the single-precision sample rate multiplied by float bits `0x3b149b93`. A control tick occurs every interval plus one enabled frames. Physical level and pan each advance by one of forty linear increments on the tick. The stereo gains derived from those controls then interpolate across the next interval. Output uses the current pair before advancing the stereo interpolation. A new target replaces the remaining steps from the current value. Disabling the amplifier freezes this processing.

## Original application exports

Two private projects each played the same sustained A4. At beat 6 the first project raised the normalized level from 0.474311769 to 0.7. The second moved pan from center (0.5) to hard right (1). Both returned to their original settings at beat 8. Each transition spanned 1/65,536 beat. The original exported four bars to 48 kHz, stereo, 24-bit PCM without dithering or normalization.

The two arrival samples were measured from the level export. The same arrivals predicted both directions of the pan export. No level, pan or duration parameter was fitted. The table gives the residual relative to the energy of the exported moving signal, using 5,050 frames around each edit, and the maximum absolute 24-bit sample error. The instantaneous comparison uses the same arrival sample.

| Edit | First control tick, zero-based frame | Smoothed residual | Instantaneous residual | Largest error, PCM counts |
| --- | ---: | ---: | ---: | ---: |
| Level up | 143,892 | −121.54 dB | −5.64 dB | 2.11 |
| Level down | 192,070 | −121.49 dB | −5.38 dB | 2.15 |
| Pan right | 143,892 | −119.49 dB | −7.71 dB | 1.18 |
| Pan center | 192,070 | −119.55 dB | −7.59 dB | 1.17 |

The control ticks are 442 intervals of 109 frames apart. Their offsets relative to the ruler were −108 and +70 samples. Halftrack reproduces the amplifier response and keeps its existing engine automation schedule. The measured offsets apply to these captures only. PCM payload SHA-256 values were `7789e42cd8bc9562cbb4adfc3bb9665dfa46274fe98e23d993cc5ad4222d7f53` for the level export and `0939644ecfb79f5830624ac83203b3bc2d28d7e6893b08a9078e7684f9e4508f` for pan.

## Halftrack Session exports

A normal Halftrack project recorded the same near-step automation on the device parameters and exported the sustained MIDI note. Both level and pan began moving on frames 144,138 and 192,207, respectively 246 samples (5.125 ms) and 137 samples (2.854 ms) after the original application. QA derived gains from 64-frame windows in each application's actual renders. Before timing alignment the level transition residuals were −25.72 and −30.30 dB, and the pan residuals were −27.75 and −32.78 dB. After aligning only those two arrivals, residuals were −118.91 and −118.68 dB for level, and −116.62 and −117.14 dB for pan. These comparisons cover the sustained note in a Session. They expose the remaining host automation scheduling difference separately from the instrument’s gain trajectory.

## Held-out host timing measurements

Three additional paired A4 renders used 16 level changes each at 48 kHz. In the first, eight distinct positions within a 512-frame block were tested in both directions. In the second, positions near block boundaries were selected in advance to distinguish six candidate musical-time rounding rules from direct block rounding. The third reversed every level change in the second project and retained its event times, note, device and routing.

Every reference level change began on the same 109-frame amplifier clock. None of the seven candidate admission rules predicted every arrival in both halves of the held-out set. Reversing the 16 edits left every measured arrival unchanged in both applications. For 14 of the 16 boundary edits Halftrack's first change landed 464 samples after the reference, or 9.667 ms. Across the initial 16 edits, Halftrack ranged from 81 samples earlier to 573 samples later. A fixed timeline offset would worsen some of the matches. These checks measure the two hosts' delivery of automation to the amplifier independently of the ramp arithmetic.
