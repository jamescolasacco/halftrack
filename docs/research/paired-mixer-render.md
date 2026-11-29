# Mixer and WAV comparisons with the installed application

On November 28, 2026 the installed macOS 12.2.1 application and a native build of Halftrack rendered the same generated eight-second stereo file through their normal arrangement, track, main and export paths. Halftrack's test-build command sets up a real Session. Each original export was performed in the application's own Export Audio/Video dialog. The source was a 997 Hz sine at half scale, quantized to signed PCM24, at 48 kHz and 120 BPM. Each set contained one audio clip with zero fades, no warping or effects, center pan, main at unity and a four-bar render selection. The original file-location issue found in the first draft of the fixture was corrected before taking measurements. A nonzero unity render matched the source byte for byte.

## Decoded audio

Every comparison starts at frame zero, includes both channels and runs to the end of the file. No trimming, alignment, normalization or dither was used. WAV headers can differ. The hashes cover just the interleaved samples.

| Track and file format | Equal channel samples | Maximum difference | SHA-256 of the sample payload |
| --- | ---: | ---: | --- |
| Unity, unassigned, PCM24 | 768,000 / 768,000 | 0 | `5c5f443b53979dd1d81c9a3fa68cbdd2ba9e804f681e9b81a674a01a164c1070` |
| −69 dB, side A, center Constant Power, PCM24 | 768,000 / 768,000 | 0 | `0d2039545940e7775d22c8d82079282c91be29af0203faa77e2bff78a67bed0f` |
| −65 dB, side A, center Constant Power, PCM24 | 768,000 / 768,000 | 0 | `6347c14a1b066b44e11c3d9f9e1d28e263d62956eac891b834c88c75534c4901` |
| −65 dB, side A, center Constant Power, float32 | 768,000 / 768,000 | 0 | `4ba0b34c8ac61c61d573f26057734dcc2170a68ccc11644bb2e89852feda44b1` |

The −65 dB test exposed three distinct behaviors. The main executable at ARM64 addresses `0x10193ce78–0x10193ce94` (end excluded) multiplies the side and level gains and gates the result at `0.00032f`. Its slice SHA-256 is `b37cb738442bba7787457fe751b0e3f9fbdabc662d8d491d1d9aa46b120bd3fc`. Separate signed half-step inputs exposed how the WAV exporter rounds. Correcting export rounding alone left 64 of 768,000 PCM24 words differing by one. The independent float export showed that the original applied one combined gain, with bit pattern `0x39d079b6`, to each sample. Applying Halftrack's crossfade to the mixer coefficients before multiplying the audio removed those final differences in both formats.

## Rounding probes

A separate floating-point input visited 98 values per bit depth, including negative and positive exact half steps, values on both sides of those steps, both clipping limits and values beyond full scale. Each input value was held for 512 frames and the sequence repeated to fill four bars. For each depth, all 768,000 original words agreed with nearest-integer rounding with ties away from zero and saturation at the signed limits. The 16-bit reference PCM hash is `9dab32d6d538abda455e76db170af90ddc99c04aeed89450a79ba2c4d9ef1112`. The four additional AIFF and FLAC exports at 16 and 24 bits matched the corresponding WAV on all 768,000 decoded samples apiece. At 24 bits the probe PCM hash is `5cf4ecab983956c34eba9c59a5fdd6af667dfe87ddead52053301d682e5fdaec`. The production writer quantizes full-project and selected-range exports in all three containers. Floating-point WAV retains the original mix precision. The complete Mac export suite passed both bit depths on both export paths for every container.

A second probe used the four neighboring representable floats on either side of selected integers and half steps. It covered 930 distinct inputs at 16 bits and 772 at 24 bits. The three formats again agreed on every sample. One subtlety matters near digital silence. If the scaled sample equals the closest float below 0.5, the original still writes +1. The corresponding negative input writes −1. Its signed half-step addition rounds in single precision before truncation. Conventional real-number rounding would miss 1,792 of the 768,000 channel samples in each probe export. The tests pin the observed codes for every unique input and exercise them in actual full and selected exports. The PCM16 and PCM24 edge-file hashes are `42926b6edc072d03a61c095963e7da63b7feee89557a63935dff398bc0508b46` and `96685d470cbc533d1901c8b835050ae3e13f013f45d504b9768025f98a6626c5`.

The native crossfade test checks the gain threshold, a real floating-point render, both channel outputs and the unassigned case. The export tests cover full and selected renders at the sampled word depths. The mixer comparison covers fixed settings at 48 kHz. Other crossfader curves, moving controls and physical interface output need their own measurements. [Crossfader behavior](crossfader-contract.md) · [Render setup](../../tests/CrossfadeRenderFixture.cpp) · [Integer export tests](../../tests/AudioExportTests.cpp)

## Dither

The export menu offers No Dither, Rectangular and Triangular. The final integer writer adds the selected noise after resampling, normalization and mono mixing. It uses the same sequence for successive left and right samples. An ordinary new export starts from a fresh process-generated seed. Selecting either measured shape for 32-bit floating-point WAV leaves the audio unchanged, as confirmed by the original app. Noise-shaped modes remain unimplemented.

The original recorder's 16- and 24-bit methods dispatch through `0x101fa6c1c` in the main ARM64 image. The two ordinary shapes use the methods at `0x101fa6e84`, `0x101fa6ec4`, `0x101fa6f20` and `0x101fa6f7c`. Original instruction execution covered 56 settings, 28,784 floating outputs, 14,392 sequence states and 21,588 stored values, including one- and two-channel configurations. The separate native host comparison used the eight-second generated 997 Hz tone. For each file, the first 128 stereo frames uniquely identified the dither sequence phase. The remaining 383,872 frames independently tested it.

| Original GUI export | SHA-256 of the decoded PCM |
| --- | --- |
| Rectangular, 16 bits | `3df66e92f76345e348ef9f34c6d6826e7b13f7c75fe805a8d9ff5a580e791dfb` |
| Triangular, 16 bits | `dffba4f70b3e9b0a73e122520418e7c445e0126e2c05220c3b5de1cf12fee2b1` |
| Rectangular, 24 bits | `c11a3a7f77e28d47e23b15ec4ad89762d93fe08a922716445d64794ec290941b` |
| Triangular, 24 bits | `33f11b77698d228e382659d96aad2afea05c324352d24034a9d7fc2abdcc0421` |

With each starting phase fixed, Halftrack's normal full-project or selection exporter reproduced all four files exactly, including 3,070,976 channel samples held out from phase identification. New unseeded exports can differ at the level of the dither. The native export window tests also exercise the default, option names, selection transfer and floating-point behavior. [Noise generator](../../src/PcmDither.h) · [Seeded writer tests](../../tests/PcmDitherTests.h)

## Main stereo pan

On November 29, 2026, macOS 12.2.1 and Halftrack rendered the same generated eight-second, half-scale 997 Hz PCM24 stereo source at 48 kHz. The project contained a single audio track feeding the Main output at unity. In the original, Main pan moved through five positions and held each long enough to measure. Halftrack exported each static position through its normal offline renderer. All files spanned 384,000 stereo frames. The comparisons used 24,000 settled frames at each position. Normalization, dithering and fades were off.

| Main pan | Original left gain | Original right gain | Identical PCM24 channel samples |
| --- | ---: | ---: | ---: |
| Centre | 1.000000000 | 1.000000000 | 48,000 / 48,000 |
| Hard left | 1.414213602 | 0.000010005 | 48,000 / 48,000 |
| Half left | 1.306563081 | 0.541196134 | 48,000 / 48,000 |
| Half right | 0.541196134 | 1.306563081 | 48,000 / 48,000 |
| Hard right | 0.000010005 | 1.414213602 | 48,000 / 48,000 |

All 240,000 compared channel samples matched. The gains are least-squares estimates from quantized audio. The steady coefficients are √2 times cosine and sine of (pan + 1) × π/4, each floored at 0.00001. The source PCM SHA-256 was `5c5f443b53979dd1d81c9a3fa68cbdd2ba9e804f681e9b81a674a01a164c1070`. The original pan sweep's decoded PCM SHA-256 was `a52a470a9443b5e2e02600bc855bdded88f2eac8d4185c0f207f4dd2d0aea75f`. This comparison covers static stereo output. Transition timing between positions, independent left/right source material in the original, separate Cue outputs and physical device output remain unpaired. Halftrack’s master-output test independently renders separate left- and right-channel events with a summed return across the five positions, undo, redo and project reload.

The original ran in a separate process using a generated project and temporary built-in speaker output for the offline export. Its microphone stayed disconnected. The other open project retained its existing input and output during the run. Both processes' settings were verified after restoration. Early silent probe renders with unresolved project media were excluded.
