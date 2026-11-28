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

The native crossfade test checks the gain threshold, a real floating-point render, both channel outputs and the unassigned case. The export tests cover full and selected renders at the sampled word depths. The host comparison does not establish all crossfader curves, moving controls, other sample rates, dither or audio-interface output. [Crossfader behavior](crossfader-contract.md) · [Render setup](../../tests/CrossfadeRenderFixture.cpp) · [Integer export tests](../../tests/AudioExportTests.cpp)
