# Pulse oscillator and width

## Component evidence

Reference 12.2.1, ARM64 Analog image SHA-256 `91e72fa0e582db6540343251174951f425028f1d74e660b6ceb5ec8d068250f7`. The local original shape dispatcher at `0x37b28` selects the pulse path at `0x3869c` for shape value 2. The captures use an active oscillator with synchronization, sub oscillator and width modulation disabled. Halftrack retains its own waveform numbering.

The normalized control maps to a two-segment scalar and then to physical duty. At positions 0, 0.25, 0.5, 0.75 and 1, the measured duties are 0.03649635, 0.15328467, 0.27007300, 0.38503650 and 0.5. Each physical oscillator schedules alternating edges in its ring and applies a leaky integrator. Halftrack generates all 833 fractional-delay impulse coefficients from the windowed sinc expression reproduced in the [saw study](analog-saw.md). It reuses that table outside the audio callback.

Each active control tick is 41 audio frames apart. A width notification schedules 100 linear duty increments. At the control tick, the source uses the new target period and current physical duty to form a narrow-half duration, keeping at least two samples for each half. The effective period has a four-sample minimum. Its change and the narrow-half change both ramp across the intervening 40 frames.

Private cross-checks exercised 1,029 width positions, 147,456 source frames over four sample rates and two block partitions, plus 9,660 frames with repeated and reversed width notifications and full settling. Every measured output word matched the production scalar implementation on the Mac. The source fixture initializes its duty at the requested setting and effective width in samples at the base period times that duty. A separate normal MIDI test exercises independent physical oscillator slots.

## Hosted A4

Both applications exported four bars at 120 BPM, stereo 48 kHz PCM24, with normalization and dither off. The generated four-second A4 uses the first pulse oscillator, one filter and one amplifier. Only the width position changes. Measurements use seconds 2–4, with a Hann window for harmonic levels. Pitch uses a least-squares fit of positive-going crossings.

| Width position | Original Hz | Halftrack Hz | Fundamental difference, dB | Largest relative H2–H16 difference, dB | First sample above 0.00001, Halftrack delay |
| --- | ---: | ---: | ---: | ---: | ---: |
| 25% | 440.093691 | 440.093674 | −0.000285 | 0.0000019 | 17 frames |
| 50% | 440.093694 | 440.093676 | −0.000284 | 0.0000064 | 24 frames |
| 75% | 440.093689 | 440.093677 | −0.000284 | 0.0000030 | 25 frames |

A separate one-second sustain comparison measured the RMS of the direct sample difference, relative to the original signal. At 25%, 50% and 75%, the unaligned differences were +3.75, +4.17 and +3.36 dB. The best integer alignment within ±56 frames was a 28-frame Halftrack delay in all three recordings. Compensating it during analysis gave −40.32, −42.62 and −42.51 dB. Halftrack applies no timing compensation.

The sample comparison covers the running source. The hosted measurements cover fixed width on one note and include the full project’s rendering path. Sub oscillator, hard sync, external width modulation, idle-slot clocking, source/model changes during a playing note and host automation notification timing need separate comparisons.
