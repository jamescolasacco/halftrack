# Poly Synth saw oscillator

The 12.2.1 ARM64 Analog component had SHA-256 `91e72fa0e582db6540343251174951f425028f1d74e660b6ceb5ec8d068250f7`. The original module constructor at `0x34ec4` creates a fractional-delay impulse table. At `0x37b28` oscillator shape 1 with sync off selects the routine at `0x37fbc`. The original stock preset stores that shape on both oscillators. The comparisons below disable the sub-oscillator and pitch modulation.

The table consists of 833 evaluations of a sinc function multiplied by a Hann window. Its spacing is 1/32 sample and it spans −13 through +13 samples. The output routine places a new fractionally delayed impulse at each oscillator cycle boundary. It linearly interpolates adjacent table entries, sums overlapping impulses, subtracts the reciprocal period, then integrates that signal using feedback of 0.9995. Shape selection resets the accumulator. MIDI gates with neutral pitch envelope leave this running state intact. The receiver clamps the target period to a minimum of four frames before the same 40-frame interpolation used by the sine oscillator. The resulting upper fundamental frequency is one quarter of the sample rate.

## Component measurements

Unicorn 2.1.4 ran the original constructor's coefficient loop, actual shape dispatcher, reset receiver and complete sample routine on generated inputs. The C++ table generator matched every word on macOS ARM64. Float table SHA-256 was `b41c45adde032f3aed36c55ff63f1a7a3712c79eb463fd8c29323f293dd2250b`. Positive, negative and changing keyboard voltages were presented at 32, 44.1, 48 and 96 kHz, including values high enough to exercise the four-frame period bound. Each case ran for 2,048 samples with note gate changes, once in 128-frame blocks and again in irregular blocks. The two outputs agreed. All 131,072 float samples matched the Halftrack implementation bit for bit. Little-endian capture SHA-256 was `7afdbc369a3a8c747b3ce4cc82c94d91b6c41391317d200f9a82f269aa623ff8`.

Selecting Analog in the Saw model control applies this algorithm to whichever oscillator has Saw selected. Both are selected on a fresh instrument. Existing projects and device presets without the model property open in Classic. A missing second oscillator shape in those older files uses their previous Pulse default. The old waveform indices and automation domains retain their original values. Noise, pulse, triangle, FM, wavetable and sample playback use their own sources.

These measurements cover an active source. The lifetime of a physical reference oscillator while its device switch is disabled or while its voice is idle has not been confirmed. Hard sync and the original sub-oscillator are separate algorithms.

## Rendered applications

The installed application exported its isolated four-second A4 and six-note arrangement after changing only the first oscillator’s shape from 0 to 1. Halftrack rendered the same MIDI and literal device gain settings through its normal Session WAV exporter, using the test-build command `--render-poly-saw-fixture NEW_DIRECTORY` and its `--pitch-sweep` option. Both applications produced eight-second, 48 kHz stereo PCM24 WAVs. The existing first-filter models and amplitude envelopes still differ.

The sustained six-note measurements use 0.70 seconds starting 0.15 seconds after each scheduled onset. Pitch was measured by linear regression across positive-going zero crossings. A Hann-windowed projection at the measured fundamental and harmonics 2 through 16 supplied the levels. The harmonic columns compare each harmonic relative to its own fundamental. No amplitude normalization or time shift was applied to the fundamental measurements.

| MIDI note | Original fundamental | Halftrack minus original, fundamental dB | Largest H2–8 difference | Largest H2–16 difference |
| --- | ---: | ---: | ---: | ---: |
| 69 | 440.09397 Hz | +0.00019 | 0.03124 dB | 0.13788 dB |
| 57 | 220.04702 Hz | −0.00016 | 0.00765 dB | 0.03160 dB |
| 60 | 261.47830 Hz | −0.00012 | 0.01083 dB | 0.04515 dB |
| 61 | 277.02919 Hz | −0.00011 | 0.01217 dB | 0.05093 dB |
| 67 | 392.03652 Hz | +0.00010 | 0.02465 dB | 0.10679 dB |
| 81 | 880.18791 Hz | +0.00164 | 0.13643 dB | 0.79100 dB |

All six frequency estimates differed by less than 0.000001 Hz. In the separate long A4 take, the original crossed one PCM count at frame 47,974 and ended at 240,228. Halftrack crossed it at 48,000 and ended at 240,070. Its unaligned 2–4 second residual was +3.62 dB relative to the original. Measuring the sustaining signal 28 Halftrack samples later, with no gain adjustment, reduced that residual to −30.32 dB. 192,256 of the 384,000 left-channel samples differed over the full file. The original long and six-note PCM SHA-256 values were `ed0ef95bc8e612cdf58dfc9c3e4a6d88be23462760f51d86247896569ede9a5d` and `dbd4e8bacf7a929dbc30420654f9b134455f030c851261c411af9f15c58444a0`. Halftrack’s corresponding values were `8448a4e52a5f95d41aed55a2f8c48b6632e3577622c07c451d1447eaf3cdc4d5` and `f7624f09a91075d76186d54d6fd23e2b5ee327934913daee5c52c0df4964be48`.
