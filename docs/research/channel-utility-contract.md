# Channel utility implementation and evidence

The original Halftrack device follows the public workflow described in the [reference manual's Utility section](https://www.ableton.com/en/live-manual/12/live-audio-effect-reference/#utility), consulted 2026-10-14. That description establishes independent input polarity switches, stereo channel selection, width and alternative mid/side control, mono and bass-mono processing, bass audition, gain, balance, mute and DC removal. Single-channel selection disables width/mid-side control. This is a behavioral specification, not recovered source, and it does not establish filter coefficients, interpolation, precise order or identical sound. No reference media, presets, implementation or visual assets are distributed.

## Original signal contract

All samples use stereo floating point with headroom. Gain ranges from a serialized -100 dB silence sentinel to +35 dB. Balance uses constant-power sine/cosine gains normalized to unity at center, reaching +3.01 dB on the retained channel at either extreme. Polarity precedes channel selection. Left/Right duplicate the chosen input; Swap exchanges inputs. Stereo width multiplies the difference signal from 0 to 4 while preserving the sum. The alternate signed mid/side setting retains both components at zero, reduces side toward zero at -1, and reduces mid toward zero at +1. Mono forces the side weight to zero. Disabled values remain serialized and undoable.

Bass processing uses a bilinear third-order Butterworth crossover at 50–500 Hz, default 120 Hz. Each high/low branch factors into a first-order real-pole section and a second-order section with Q=1. Bass mono preserves mid and high-passes side. Audition returns the low band in stereo, or only its mid component when bass mono is enabled. Left and Right input selection bypass the crossover. These filters retain unweighted input history, followed by mid/side weights. Output gain/balance follows, then a 5 Hz second-order DC high-pass with Q=0.5 and unity Nyquist gain, then mute. Disabled stages skip signal processing. Enabling DC clears its history. Bass and audition switches reset or preserve crossover history according to the current mode. Gain, balance, mid/side weights and mute use five-millisecond linear transitions after first processing; discrete switches and bass-frequency coefficient changes are not smoothed. The measurements below cover static filter coefficients, state updates and full stereo exports. Control transition timing and other defaults still need paired measurement.

## Application integration

The device inserts after instrument/return input and existing insert effects, before send taps and mixer. Audio tracks, MIDI instrument tracks and returns share one processor. Add, edit, bypass, move and remove participate in engine undo. The native editor exposes every implemented parameter, groups slider drags into one undo step and follows the device's stable identity. Project XML retains all fourteen properties. Nonfinite/out-of-range values are rejected before replacing the current edit; absent properties select documented defaults.

Parameter packets cross a bounded single-producer/single-consumer queue. If full, the message-thread timer retries the latest full packet. Playback is drained before export resets that queue. Audio processing uses no owned heap allocations, locks or I/O. This does not certify the engine or arbitrary hosted plugins.

## Verification boundaries

`utility-acceptance` uses 320 independent constant-matrix cases, independent third-order bass impulse samples and frequency-response laws, closed-form two-pole DC step behavior at four rates, full-scale headroom, exact steady mute, block partition invariance, filter reset, finite-input handling, a known five-millisecond gain ramp and mono/mute transitions with existing filter history.

Generated audio and MIDI projects exercise complete-file exports, insert ordering, pre-fader return processing, bypass, removal, undo/redo, stable identity, all-property persistence, and malformed-load preservation. Production editor handlers cover gesture undo and retained disabled values; generated native-window tests cover removal, undo/reopen and project replacement. Runtime C++ allocation guards and concurrent packet checks cover the owned DSP and its queue separately.

Automated synthetic tests do not establish physical hardware performance, mouse delivery, proprietary DSP identity, long-session stability or complete device parity. Native manual checks are listed in `docs/manual-test-phase1.md` and remain unrun unless separately recorded.

## Binary-assisted filter refinement

The isolated ARM64 12.2.1 image is identified in [the recovery report](residual-extraction-recovery.md). Parameter-string references lead to registration at `0x101f65a24`; corresponding named wrappers identify the bass frequency setter (`0x101f6e634`), sample-rate setter (`0x101f6e21c`), and main processing entry (`0x101f6ecd4`). The latter calls the modern sample routine at `0x10452a388`. Native disassembly independently checks its arithmetic; inferred decompiler types and register-pair returns are not trusted as source types.

The frequency setup at `0x104529a6c` establishes a 5 Hz DC section and a separate bass frequency. The modern sample routine's state updates imply a first-order plus Q=1 second-order bass cascade, and a Q=0.5 second-order DC high-pass. These standard transfer functions replace Halftrack's provisional second-order bass/first-order DC defaults. Halftrack implements them independently as normalized direct-form filter sections with double state and the standard tangent function. Its golden impulses use a separate complete transfer polynomial, while steady-state tests use the closed-form Butterworth magnitude law.

This is a structural inference from named registration, call links and arithmetic, not a paired-render claim. The reference uses single-precision operations, fused instructions and a tangent approximation; Halftrack uses a different numerical realization. Parameter scheduling, smoothing duration, width-before-filter transients, filter-switch history and mute behavior remain unmatched or unmeasured. No extracted routine is compiled into Halftrack, no reference code was executed, and legacy device mode is not implemented.

The modern gain/balance callback (`0x104529a34`) calls the normalized stereo gain helper (`0x103e03c40`). Native instructions establish opposing quarter-wave sine gains divided by their center gains. Halftrack therefore replaces its provisional linear balance law with standard constant-power gains normalized to unity at center. Forty-one positions are checked against an independently expressed squared-gain identity. The original math-based implementation was subsequently replaced with the measured sine polynomial and evaluated at 1,025 balance positions.

## Paired stereo exports, November 28, 2026

The modern gain/balance callback in the ARM64 12.2.1 executable uses a seventh-order polynomial and divides both sides by the raw center gain, 0.7071078419685364. The isolated helper at `0x103e03c40` and its initializer at `0x103e03d4c` produced 1,025 pairs at positions from −1 to +1 in steps of 1/512. The float32 pairs in ascending position and left/right order have SHA-256 `9180fabc108ba3bd8e33d2228fe96c81200e1f4d6fb3fb10ce064d546a51c179`. Both outputs of the compiled Halftrack processor matched every captured word. At full left the retained channel gains 1.414214015007019. At half right the two gains are 0.5411955118179321 and 1.3065589666366577.

Both applications imported the same generated PCM24 stereo steps into an eight-second arrangement and exported stereo float32 WAV at 48 kHz. No dither, normalization or other insert was enabled. Each step lasted one second. The levels were (0, 0), (.25, 0), (0, .25), (.125, −.0625), (−.125, .0625), (.25, .25), (−.25, .25), and (0, 0). Halftrack used its normal insert, routing and Session export. The raw float data in both programs' files had identical hashes for all six settings below.

| Setting | Identical channel samples | SHA-256 of audio data |
| --- | ---: | --- |
| Unity center | 768,000/768,000 | `4b250768db1dcaa7310b386f17aeb285f2de5936f9f46248d984950baca244a5` |
| Full left balance | 768,000/768,000 | `492a5f21dc3ea3ae92bd55913346919b6ff0aea6ecc3ff19a8a62d83994c9781` |
| Half right balance | 768,000/768,000 | `7ce1b3c1cbddb103d1caad2e95b77021f37b5fc58e648625e36f475f692757b9` |
| Half toward side in mid/side mode | 768,000/768,000 | `c41464b95692bd7f6f2424cfe3f2b450167f63e1dbdd8a55c32338b4748a53c4` |
| Left input to both outputs | 768,000/768,000 | `c91107286583d3aac262eb1cd289bb2fbbf85bad378a86576d3f4a235fe03784` |
| Mono with inverted left input | 768,000/768,000 | `bf5530bfb6e527ffd8c29ae8cf428b65cd292f73d922a85bf6e5d07c1e960fec` |

At 200% width 672,000/768,000 samples were identical. Where a single-channel step fed the opposite output the reference rendered −0.1249999850988388 and Halftrack rendered −0.125. The measured maximum absolute difference across all seven files was 2^-26. Fades and moving controls still need paired measurement. [Production and regression tests](../../tests/UtilityTests.cpp)


## Stereo filter responses

The ARM64 sample processor at `0x10452a388` and rate initializer at `0x104529a6c` identify the two-integrator DC stage and the cascaded one-pole and two-integrator bass sections. The DC enable setter at `0x10452a358` clears both channel histories on the rising edge. Bass enable and audition changes have dedicated state resets at `0x10452a014` and `0x10452a0d4`. Each section stores single-precision state. The DC stage uses separate multiplies and adds. The bass section uses fused multiply-adds in its integrators.

The same stereo steps and export settings as above were used for four further reference captures. The offline regression generates its own input and compares each full Session export with the reference fingerprint. The fingerprint starts at 14695981039346656037 and applies FNV-1a to each interleaved 32-bit sample word, with signed zeros treated equally.

| Configuration | Measured 48 kHz stereo words | Reference fingerprint |
| --- | ---: | --- |
| DC blocker at 5 Hz | 768,000 | `983a8a33c0b10b7b` |
| Bass mono at 120 Hz | 768,000 | `373985f5f703c353` |
| Bass audition at 120 Hz | 768,000 | `23081f110752b07d` |
| Bass mono at 480 Hz followed by DC blocker | 768,000 | `9e3a27bd1beb9c10` |

The four captures cover steady control settings, stereo steps and their tails. Automated cutoff sweeps and combinations with moving width, balance or mute still need cross-application measurement. The closed-form double-precision DC step is retained as a second independent test with a 5e-7 absolute tolerance across four rates.

A separate direct sample-processor measurement ran 509 stereo frames in five configurations at each of 8, 44.1, 48, 96 and 192 kHz. Each channel used a different repeatable modular sequence to expose channel swaps and filter state. The 25 reference fingerprints cover 25,450 channel samples, including the minimum and maximum crossover frequencies. The initializer and per-sample processor were executed with a synthetic stereo buffer and zero starting state.

The original eight-second export with bass audition enabled and bass mono disabled contains the low-pass mid and side reconstructed into stereo (word fingerprint `f74da42ed7778e41`). With both switches active and Left input selected, the chosen channel is duplicated without filtering (fingerprint `2776a1d4d7a08325`). Halftrack exposes audition independently on stereo input and enables cutoff while either bass function is active.

At 300% and 400% width, the complete reference stereo steps produce fingerprints `81ebe20702608325` and `375a12166f208325`. With the mid/side balance halfway toward side and bass mono at 120 Hz, the fingerprint is `d82cc350f238e2ff`. The two intermediate width settings show small differences. At 150%, the original left-only 0.25 step produces −0.0625000149011612 on the right, while the mathematical matrix gives −0.0625. The device’s physical-control mapping for intermediate widths still needs independent measurement.

On macOS at `d81b656`, the project imported the generated PCM24 input, inserted Utility and wrote a float32 WAV through the normal Session export path for each test. The audio payloads of 15 out of 16 exports had the same SHA-256 digest as their corresponding reference exports. The 200% width case retained the 2⁻²⁶ maximum error. The 150% observation above used an additional original capture.
