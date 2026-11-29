# Poly Synth sub-oscillators

The original 12.2.1 ARM64 Analog component had SHA-256 `91e72fa0e582db6540343251174951f425028f1d74e660b6ceb5ec8d068250f7`. The level receiver at `0x363e4` sets the physical sub gain. At `0x37980` a value above the physical minimum changes the oscillator edge amplitudes, including impulses already sounding. The unsynchronised sine callback at `0x38f70` adds a separate half-frequency sine. When the sub is off, its stored phase follows the carrier at the end of the block. Saw and pulse instead alternate the amplitudes of band-limited carrier edges to produce a square wave one octave below the carrier. A falling pulse edge carries no sub transition. Selecting pulse initializes its integrator using both duty and the sub gain.

## Isolated sample comparison

Unicorn 2.1.4 ran the component using generated control, gate and pitch sequences. The measured endpoints of the sub control were 0.00999999978 and 1.000000119. The lower endpoint silences the sub. The center position was 0.101829596. On the measured Mac all 1,039 positions, including positions next to zero and 0.5, matched the Halftrack level mapping. The test checks selected values with a tolerance on other platforms because the control uses the platform exponential function.

The isolated sources produced 258,048 samples across sine, saw and pulse at 32, 44.1, 48 and 96 kHz. Seven sequences per shape included a level change while a note was sounding, turns on and off, pitch changes, and short overlapping impulses. Each sequence ran in both 128-frame blocks and an irregular pattern. All output words agreed between the reference and Halftrack. The entire little-endian float sample stream had SHA-256 `36607e994c369f550bfe9f5df89ec3f24b3e32f4794e82b1256519cf531b793e`. The committed test recreates the 129,024 distinct samples from measured physical gains and checks their digest. Sine, Analog Saw and Analog Pulse support independent levels in either oscillator slot. Earlier projects open at zero. Triangle, Classic Saw, Classic Pulse, hard sync and sub modulation were outside this measurement.

## Complete instruments

The two apps played a four-second MIDI A4 in their normal eight-second stereo, undithered 48 kHz PCM24 exports. Both notes began at the one-second timeline position. Oscillator 2, noise and unison were disabled. The table uses a two-second Hann window starting at second two. The measured frequencies were 220.0469708 Hz for the sub and 440.0939416 Hz for the carrier. No level fitting or time alignment was applied. The test build renders the Halftrack counterparts using `--render-poly-sub-fixture` and a new output directory.

| Shape and sub position | Original sub dBFS | Halftrack minus original sub dB | Original carrier dBFS | Halftrack minus original carrier dB |
| --- | ---: | ---: | ---: | ---: |
| Sine, 0.5 | −43.857838 | −0.000197 | −24.004794 | +0.000198 |
| Sine, 1 | −24.015352 | −0.000162 | −23.905688 | +0.000198 |
| Saw, 1 | −24.823964 | −0.000163 | −30.843455 | +0.000198 |
| Pulse, 1 | −24.824807 | −0.000163 | −27.320412 | +0.000198 |

All four original exports first produced a nonzero sample at frame 47,973. Their last nonzero frame was 240,228. Halftrack first produced a nonzero frame at 48,000 and ended between 240,075 and 240,078. In the sustain it lagged 46.28° at the sub and 92.56° at the carrier. The measurements establish steady-state levels on these four patches. The [full instrument comparison](analog-paired-sine.md) tracks envelope and phase differences separately.
