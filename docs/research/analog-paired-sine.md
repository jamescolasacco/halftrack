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

## Independent controls

A second four-bar set used A4, A3, C4, C♯4, G4 and A5. Notes lasted one second each. Two exports held the patch fixed and changed only the sample rate. A4 measured 440.093942 Hz at 48 kHz and 440.192658 Hz at 44.1 kHz. At the same rates C4 measured 261.478181 and 261.537105 Hz. Source inspection of the physical oscillator identified distinct approximations for the base period and the key's frequency ratio. A numerical model derived before listening to these captures predicted all 12 frequencies within 0.00062 Hz. The error changes direction across the keyboard, precluding a global tuning correction.

A separate A4 set changed only the original first amplifier's normalized level from 0.474311769 to 0.7. Its measured fundamental rose 10.32314148 dB, within 0.0000015 dB of the stage-specific gain prediction. This locates one original gain control in the audible path. The two patches still differ in routing, envelopes and distortion.

The test builds can reproduce the Halftrack arrangements with `--render-poly-sine-fixture` and the additional `--pitch-sweep` option. Both require a new output folder and use the production Session instrument and audio exporter. [Fixture and instrument tests](../../tests/InstrumentsTests.cpp) · [Voice and noise measurements](analog-voice-noise.md)
