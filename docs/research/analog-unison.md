# Unison voice allocation and detune order

On November 28, 2026 two calculations in Halftrack's Poly Synth were compared to the compiled Analog instrument distributed with the installed macOS 12.2.1 release. A 48 kHz sine patch in Halftrack makes the pitch order and the note limit audible. The numerical reference consists of the output of two bounded instruction ranges. No audio exported by the original instrument was used in this comparison.

## From the control to the pitch inputs

Addresses below refer to the ARM64 Analog component with preferred base zero, 432,640 bytes and SHA-256 `91e72fa0e582db6540343251174951f425028f1d74e660b6ceb5ec8d068250f7`.

| Evidence in the compiled instrument | Behavior used in Halftrack |
| --- | --- |
| The [setter trace](rea-parameter-dispatch.md) follows index 6 to selector 2. The graph builder at `0xaafc`–`0xab6c` registers the unison orchestrator with the identity stored at inner offset `0x2168`. Its registration at `0x30754`–`0x30788` names selector 2 `numUnisonVoices`. | The three traced settings select one, two or four layers per note. |
| The capacity getter at `0x12158` returns 32. The orchestration routine at `0x30850`–`0x308fc` clamps finite inputs to 1–32, truncates them and writes the number of note groups and layers. | Mono gets one group with all requested layers. With polyphony above one, groups are the larger of one and the integer quotient of polyphony divided by requested layers. Each group has the smaller of polyphony and requested layers. Eight voices and four layers therefore leave room for two keys. |
| The layer loop at `0x30978`–`0x30aac` writes coefficients into the physical voice slots. At `0x312f8`–`0x31314` the receiver multiplies depth by the signed coefficient and adds it to each pitch input. | The first layer stays on pitch. Successive layers use +1, −1 and +2 times the detune depth. At a depth of 20 cents the four offsets are 0, +20, −20 and +40 cents. |
| Parameter notifications at `0x30ac4` flag voice-layout changes. Processing at `0x30db0` checks those flags. The cleanup at `0x31014` flushes queued events and issues immediate note-offs for tracked active layer notes. | Poly Synth releases held and sustained notes when the effective layout changes. Its own envelopes and MIDI handling govern subsequent tails. |

## Comparing the actual instructions

Unicorn 2.1.4 on Apple Silicon executed each arithmetic range directly from the verified slice. Only the selected instructions and synthetic data were mapped into the emulated CPU. Both runs stopped before any call to another routine. The application bundle and source slice remained unchanged.

| Range, end excluded | Inputs and observations | SHA-256 of executable range |
| --- | --- | --- |
| `0x30850–0x30900` | Fixed capacity 32. The 1,024 integer pairs from 1 through 32 and 253 finite fractional or out-of-range pairs produced 1,277 group/layer pairs. The test read the two result fields and confirmed that the configuration flag cleared. | `89cbec8a2160ac8e2f618580e1fb62aba64353838e6243626011c8f699f95747` |
| `0x30978–0x30ab0` | For each of the one-, two- and four-layer settings, the test read all 32 destination slots. All 96 received the input depth and the expected signed factor. Slots 0–7, 8–15, 16–23 and 24–31 carry the successive factors for four layers. | `3bad0e7344f4eaac9a455792dc96ee623d083821d0e6f88c011ea9682bd29098` |

A separate C++20 executable included Halftrack's production header and compared each of the 1,373 results to the corresponding emulator output. There were zero differences. The regular instrument acceptance suite repeats the integer grid and pitch-factor checks using digests of the captured output bytes. It also renders a controlled sine chord, measures which notes survive, checks layer pitch order in stereo and checks release tails after a layout edit. The local measurement CSV hashes are `eb1306a0275b54996a1616b9c6d279d0d2b5c33bae672c8006b5c7a392972a9c` for budgets and `d0a86f78b8b2c4011f0d9feee0b0ae9f7c835c3da86f8fe78e9dc26f636a88b4` for factors.

## What remains audible

Halftrack still exposes its own cents control. The original uses a nonlinear normalized detune control. Its note fan-out can also delay successive layers. This work establishes neither that delay nor knob-position equivalence in Halftrack. Halftrack uses its own stereo placement, oscillator, filters and envelope. A separate inspection of the original allocator found two different stealing policies. Its factory-initialized Smart mode matches a stored pitch and channel first, then considers released slots and event order. For an all-held chord of distinct notes it selects the oldest held note. Round Robin uses a cursor. The registration at `0x4d28c`, note-on calls at `0x4d7e4` and `0x4d824`, Smart selection at `0x4dd80–0x4dfac` and rotating selection at `0x4dffc–0x4e118` establish that distinction. The Halftrack chord test exercises the all-held case. Mode selection by the original host, released-note ordering and full stealing-policy equivalence remain unmeasured. Its older three-layer option remains available for existing projects. A full-instrument comparison still requires paired reference renders.
