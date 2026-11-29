# A4 and pitch-class comparisons through the complete instruments

The installed ARM64 12.2.1 application and Halftrack both played an eight-second arrangement at 120 BPM. A single MIDI 69 note at velocity 127 starts at 1 s and stops at 5 s. A native Analog was inserted using the reference application's instrument browser and saved in a disposable local project. The comparison patch uses oscillator 1's sine shape, oscillator 2 and noise off, one voice layer, filter 1 open, modulation off, full envelope sustain and minimum attack/release controls. Oscillator, amplifier and master gains retain the original patch's per-stage values. Halftrack uses its corresponding single-sine test patch with its own amplitude and filter settings. Its optimum gain match had yet to be established.

With no audio hardware selected, Analog rendered silence even when the native device was on. Under the identical routing, the Drift control rendered a nonzero signal. Selecting only the built-in output enabled Analog's offline export. The audio input stayed disconnected throughout and both device selections were subsequently restored. The reference exported four bars of undithered stereo PCM24 at 48 kHz. Its two independent copies matched over all 384,000 frames and both channels, PCM SHA-256 `21353317725e691d156839a528176d705f67a797d96a368429b831c776a94ae2`.

## Baseline before the oscillator tuning change

Two fresh Halftrack processes also produced identical audio. Its earlier PCM SHA-256 was `d5e3adc1ab128558febea15dd2bf5d85eab65820905c760fda2b41c770667477`. Numbers below describe the complete returned waveform before any alignment, level fit or phase compensation. The steady harmonic measurements use samples from 2–4 s.

| Measurement | Original Analog | Halftrack baseline |
| --- | ---: | ---: |
| A4 fundamental | 440.09394 Hz | 440.00000 Hz |
| Peak absolute sample in the measured sustain | 532,373 counts | 2,097,027 counts |
| Combined harmonics 2–8 relative to fundamental | −37.57 dB | −153.73 dB |
| First nonzero frame | 47,973 | 48,001 |
| Last nonzero frame | 240,228 | 240,078 |

The baseline fundamental was 11.9744 dB louder in Halftrack. The complete instruments differed in level, phase, harmonic content, onset and release. Samples of silence outside the note would inflate a whole-file percentage, so the instrument is tracked using its measured behavior and the waveform difference while sounding.

## After the native oscillator pitch calculation

Halftrack's production Poly Synth rendered the same twelve notes through its ordinary Session exporter after the base-period and keyboard calculations changed in `cceb20e`. The worst absolute frequency difference was 0.000668 Hz at 48 kHz and 0.000610 Hz at 44.1 kHz. The four-second A4 changed from 440.000000000 Hz to 440.093678858 Hz, against 440.093941576 Hz in the original. This reduced that pitch error by 99.72%. The underlying native code also matched both measured oscillator periods in all 9,216 combinations and all 1,080 tuning-change outputs.

The frequency comparison does not assess the whole sample stream. At this revision the six-note fundamentals still ran 11.9350–11.9384 dB louder in Halftrack. The long A4 attack and release had the same timing differences as the baseline. Every sample in the 96,000-frame sustain comparison differed. Correcting gain and phase for analysis left a residual 37.47 dB below the original sustain. The oscillator-shape and amplifier stages are tracked separately.

## Independent controls

A second four-bar set used A4, A3, C4, C♯4, G4 and A5. Notes lasted one second each. Two exports held the patch fixed and changed only the sample rate. A4 measured 440.093942 Hz at 48 kHz and 440.192658 Hz at 44.1 kHz. At the same rates C4 measured 261.478181 and 261.537105 Hz. Source inspection of the physical oscillator identified distinct approximations for the base period and the key's frequency ratio. A numerical model derived before listening to these captures predicted all 12 frequencies within 0.00062 Hz. The error changes direction across the keyboard, precluding a global tuning correction.

A separate A4 set changed only the original first amplifier's normalized level from 0.474311769 to 0.7. Its measured fundamental rose 10.32314148 dB, within 0.0000015 dB of the stage-specific gain prediction. This locates one original gain control in the audible path. The two patches still differ in routing, envelopes and distortion.

The test builds can reproduce the Halftrack arrangements with `--render-poly-sine-fixture` and the additional `--pitch-sweep` option. Both require a new output folder and use the production Session instrument and audio exporter. [Fixture and instrument tests](../../tests/InstrumentsTests.cpp) · [Voice and noise measurements](analog-voice-noise.md)

## After the sine source reconstruction

Poly Synth played the source recovered in `c173502`. The scalar source matched 4,608 original sample/phase pairs. The complete isolated oscillator also matched 12,336 successive samples across three sample rates, changes to pitch, gate events and irregular block sizes. These measurements cover the sine with sub-oscillator mix zero and hard sync off.

Twelve notes newly exported from the complete Halftrack application at 44.1 and 48 kHz were within 0.00000010 Hz of the original recordings under the same estimator. For the sustained A4, the second harmonic was −37.8620 dBc versus −37.8635 dBc in the original. The harmonic measurements use a two-second Hann window to reduce spectral leakage. The A4 fundamental at this revision was 8.8618 dB louder. Optimizing a single positive gain and fractional time shift for analysis brought the residual to −55.59 dB relative to the original sustain, compared with −37.47 dB before the waveform change. This fit used a radius-16 Blackman-windowed sinc and shifted the signal by 28.04 samples. The two applications' exported files themselves kept their actual timing and level. Halftrack's note first sounded at frame 48,000, and its final nonzero release sample was 240,078.

## Independent amplifier, oscillator-level and output controls

Eight additional original four-second A4 exports changed a single control each from the same project as the reference sine. The fixture kept the other oscillator and noise source off. Mid-note fundamental levels are relative to the center-pan stock-level A4 recorded above. “Silent” means every sample in that channel of the eight-second output was zero.

| Change in the original patch | Left | Right |
| --- | ---: | ---: |
| Amp 1 off | Silent | Silent |
| Amp 1 pan at 0 | +2.868442 dB | Silent |
| Amp 1 pan at 0.25 | +2.264944 dB | −5.339704 dB |
| Amp 1 pan at 1 | Silent | +2.868442 dB |
| Oscillator 1 level from 0.8062000275 to 0.5 | −15.050425 dB | −15.050425 dB |
| Oscillator 1 level to 1 | +9.525717 dB | +9.525717 dB |
| Instrument output from 0.7047889829 to 0.5 | −6.020766 dB | −6.020766 dB |
| Instrument output to 1 | +6.020434 dB | +6.020434 dB |

The first amplifier's standalone sample transform was also measured directly at 1,037 knob positions and 4,032 combinations of signal, pan, gain, envelope depth and enable state. Halftrack's `VoiceAmplifier.h` matched all 5,069 results. The source and master gain ratios in the table independently matched predictions from the two control laws. The stock oscillator and output settings are distinct from the per-voice amplifier's normalized level of 0.474311769, approximately −18 dB physical gain. None of these gains was fitted to the whole file.

## After the amplifier, source and master gain changes

With the independently measured oscillator level, amplifier and instrument output on their recorded settings, the sustained A4 fundamental in Halftrack measured 0.050041 dB above the reference. Before the waveform and stage changes the difference had been 11.9744 dB. Raising only the first amplifier from 0.474311769 to 0.7 changed the original by 10.32314148 dB and Halftrack by 10.32314153 dB. The first and last nonzero frames still depend on the host's note scheduling and the envelope. The comparison uses the different native filter implementations in the two synths.

## Output at high levels

In two original PCM24 exports of the same loud patch, setting oscillator, amplifier and instrument output levels to one pushed the file against the integer limits. Floating-point exports of the quiet, loud center and loud quarter-pan notes exposed the signal above those limits. During the center sustain, the original reached 3.823531. At quarter pan the channel peaks were 3.912404 and 3.160713.

The instrument divides the summed signal by four before the output module and multiplies its result by four at the host boundary. This puts the soft knee at ±2.8, with an asymptote at ±4, in the host's amplitude units. Normal steady samples between the tiny-value gate and this knee pass through at unity. The control-derived ratios predict the loud original from its quiet recording. Including the scaled output curve gives residuals of −137.9 dB relative to the center signal and −139.8/−130.7 dB for the quarter-pan channels over 96,000 frames. Straight linear gain gives −8.25, −3.27 and −36.42 dB respectively. These particular residuals compare two recordings from the original to isolate its transfer. Full Halftrack instrument exports also include source, filter, timing and envelope differences.

The direct output test compared 40,832 individual native outputs across 11 block layouts, including scalar tails and values on each side of the knee. The shared C++ output function matched all of them. The native path applies it after summing amplifier outputs and applying the instrument master, before Halftrack's separate output trim. Older saved mix-mode instruments retain their earlier gain path.

In three new full-instrument float exports, Halftrack reached 3.824893 at center and 3.913098/3.166605 at quarter pan. Those peaks differ from the reference by 0.001362, 0.000695 and 0.005892 respectively. Across the nine single-control PCM24 comparisons, each non-silent channel’s relative level change was within 0.000022 dB. The disabled amplifier and the silent channel at each pan endpoint matched every zero sample. These are working-instrument comparisons through the Session exporter.

## Note timing

At each of 44.1 and 48 kHz the original rendered 28 separate A4 notes with irregular starts and durations from the same four-bar arrangement. The first nonzero frame of all 56 notes fell at frame 33 modulo 44 for these two renders. Relative to the requested start rounded to the nearest output frame, errors ranged from −39 to +22 frames at 48 kHz and −42 to +6 frames at 44.1 kHz. A repeat 48 kHz export was identical. The separate long-A4 fixture started at a different residue within a 44-frame period. These observations do not justify shifting every MIDI note by a constant number of samples.

## Finite amplifier sustain

A four-second A4 continued to lose amplitude during its held portion. At 48 kHz, 200 ms Hann-window measurements of the stock reference fell from 531,171 at 1.115 seconds to 525,569 at 4.800 seconds, in 24-bit PCM counts. Halftrack's previous held level stayed at 531,358. Two new renders changed only the first amplifier envelope’s sustain time. The normalized positions 0.5 and 0.9 correspond to 10.36927 seconds and 401.00476 seconds. At the stock maximum the duration is 1,000 seconds.

The reference image and version are identified [in the original capture](analog-unison.md). On ARM64, the first amplifier envelope is constructed from the factory at `0x4734` through wrapper `0xd81c`. Its initializer at `0x2e6cc` registers the 0.1–1,000 second range. A separate amplitude and countdown comparison exercised the actual segment initializer at `0x256c0`, duration edits at `0x25b54` and the active renderer at `0x2f148`. For a target of zero, the exponential step multiplies the previous level by negative feedback, then uses a fused multiply-add with the fixed asymptote. The segment emits its current level before advancing. At full sustain and 48 kHz, the first seconds of the stock curve lose one single-precision step (2⁻²⁴) each frame. This predicts the roughly 1,520 counts per second measured from the previous Halftrack level.

The regression compares 1,548 pairs of current level and remaining frame count from the original exponential segment. They cover five sample rates, four starting amplitudes, seven durations and duration edits while sounding. A second test compares time-window level changes against the three complete reference renders. Halftrack exposes the measured time in seconds when Amp 1 is on and the sustain mode is Timed. A Hold setting preserves previous projects and presets. Attack, decay, release, envelope looping and whole-note phase remain separate comparison targets.

A subsequent eight-second Halftrack Session export confirmed the sustain result on the complete instrument. With the same historical Halftrack filter used at the previous checkpoint, the A4 fundamental over seconds 2–4 differed from the reference by +0.000198 dB at 1,000 seconds, −0.034927 dB at 10.36927 seconds, and −0.000379 dB at 401.00476 seconds. All three remained approximately 92.56° behind the reference. The fixtures have different attack and decay durations, so their sustain countdowns start at different times.

## First-filter low-pass response

The original four-bar note was rendered again with Filter 1 bypassed. Two further renders changed only cutoff and then resonance. The original module's settled bypass copies input directly to output. These four renders isolate a transfer from the same generated input.

| Original controls at 48 kHz | A4 level change | A4 phase change |
| --- | ---: | ---: |
| 22,000 Hz, Q 0.1 | −0.001000 dB | −1.374487° |
| 833.78235 Hz, Q 0.1 | −10.378254 dB | −133.199173° |
| 833.78235 Hz, Q 3.5621593 | +4.450159 dB | −42.330563° |

A native browser insert saved by the installed application independently recorded Filter 1 enabled, type 1, cutoff position 1 and Q position 0. The stock device saved in a different project has the same base controls. This supports selecting the four-pole model with a 22,000 Hz base cutoff and Q 0.1 for new instruments. The fresh insert also includes filter drive and envelope modulation; the A4 measurement holds those off.

The physical receiver ranges are 30–22,000 Hz and Q 0.1–120 (`0xff68`, `0x3d3c4`). The factory filter dispatches from `0x3ea74`. For the four-pole low pass, the coefficient builder at `0x45388` uses the square root of Q in each of two equal sections and caps the cutoff at 0.49 times the sample rate. If `w` is the ratio of the tangents of π times signal and cutoff frequency over sample rate, the steady response is `1 / (1 − w² + j·w/√Q)²`. The two held-out settings above gave model predictions of −10.378241 dB and +4.450163 dB without adjusting parameters to match the recordings.

The native block renderer at `0x45ed0` and eight-frame kernel at `0x441c8` were exercised at six sample rates with six cutoff and six Q settings. The selectable Halftrack model reproduced 39,096 output samples and every coefficient on the tested Apple Silicon machine. A separate 20,964-sample comparison from the complete filter audio callback at `0x3f53c` confirmed the subdivision into approximately one-millisecond control intervals across 19 buffer sizes and six sample rates. The portable regression also exercises the sample kernel with measured coefficient words independently of the system trigonometry library. Static filter response, the three recorded A4 configurations, and fixed-parameter block processing are covered. The original’s full modulation routing, bypass transition, and other filter types remain separate work.

A second set of eight-second Halftrack Session exports repeated all four first-filter takes at 48 kHz and 24 bits. The amplitude and phase below use a two-second Hann window, beginning at second two, centered on 440.0939416 Hz. Each application's filtered note was divided by its own bypassed note. Across the three settings, Halftrack's filter differed from the original by at most 0.000000042 dB in gain and 0.0000011° in phase at A4. The second and fourth harmonics differed by at most 0.00179 dB and 0.0122°. The eighth harmonic at the two middle-cutoff settings was smaller than one PCM count in both applications. Its estimated transfer differed by as much as 0.086 dB and 0.92° there.

The complete filtered note retained a measurable difference at every setting. Halftrack's A4 fundamental was 0.000284 dB lower and 92.41973° behind the original. Both applications produced identical left and right channels within each of these centered, single-note exports.

Halftrack’s modulated two-note stock phrase at 48 kHz differs by a maximum 8.88314e-5 in float amplitude between one-frame and 509-frame buffers. The new filter updates modulation at block subdivisions and changes arithmetic for scalar tails, as observed in the native per-voice renderer. The stock-phrase bound of 1e-4 is an internal regression budget. Independent native block fingerprints remain the accuracy checks. Standard filter mode continues to require bit-identical output across partitions.

## Full amplifier contour and retrigger

The original first-amplifier envelope audio callback at `0x2ec64` connects its gate, retrigger and amplitude inputs to the stage processor at `0x2f148`. The range constructor at `0x2e6cc` supplies a 5 ms to 15 s time range for this envelope. The stock first-amplifier controls were checked against two separate saves. They select exponential motion, minimum attack, decay position 0.6000000238, sustain position 0.5 and release position 0.5718053579. Their measured physical settings are 5 ms, 625.45258 ms, 0.5 and 499.95425 ms. The controlled A4 cases disabled velocity modulation and used the existing no-loop gate path.

A comparison of the complete original envelope callback at five sample rates exercised three envelopes, both slopes, reattacks during attack and release, complete releases and multiple block boundaries. All 168,132 sample words matched the Halftrack stage. Active attack, decay, sustain-level, sustain-time, release-time and shape edits matched 55,656 more original samples. The shape selected during a stage takes effect at the next stage boundary. The exponential shape can slightly overshoot its target on the frame before switching stages. Retrying a sounding note with non-legato gate behavior first ramps a level above 0.0001 to zero over 1 ms. Rate, target, and shape changes preserve the stored physical controls. Native loop and free-running modes are outside this comparison.

Two additional original-host renders held all four knobs at positions 0.4, 0.5, 0.35 and 0.5, changing only the envelope slope. These map to 126.11596 ms attack, 282.63125 ms decay and release, and 0.3527559 sustain. Relative to the short-envelope control, their modeled attack and decay gave residual levels between −113.7 and −118.4 dB when aligned by 64 frames in the measured interior windows. The exponential-to-linear release ratio gave a −100.6 dB residual when aligned by −12 frames. These two offsets are measured at the original recorded envelope edges. The earliest nonzero original sample precedes the scheduled note; the cause of that early output and the host gate offsets remains open.

Halftrack's normal Session export then produced three corresponding eight-second stereo WAVs. At the A4 fundamental over seconds 2–4, Halftrack differed by −0.0000333 dB on the minimum-time control, −0.0000473 dB on the exponential contour, and less than 0.00000001 dB on the linear contour. The approximately −92.41973° whole-note phase difference persisted on all three. Comparing the exponential-to-linear sample ratios across applications gives unshifted errors of −38.22 dB during attack, −47.12 dB during decay and −53.07 dB during release. With the previously measured gate offsets, these errors fall to −103.21, −101.95 and −95.25 dB respectively. The comparison uses samples where the Halftrack linear envelope render exceeds 0.001 amplitude to avoid division near zero.
