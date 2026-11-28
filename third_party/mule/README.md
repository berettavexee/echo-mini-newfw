# MULE decoder (fixed point, for core B)

The decoder of MULE, a lossy music codec designed for this player (stream format v5, specified in
the mule-audio repository's `spec/FORMAT.md`): an MDCT codec (2048/256 blocks, 44.1 kHz, stereo)
with per-band energies, explicit allocation, trellis-coded quantization, adaptive rANS coding,
noise filling and folding in short frames; in Ogg (`MULEHead`, `MULETags`, then audio packets).

Copied unmodified from mule-audio (`core/`): only the decoder's files. Integers only: no floating
point, no libm.

| File | Content |
|---|---|
| `dec.c` | the decoder (stream syntax, reconstruction, IMDCT through an n/4-point FFT, synthesis), int16 output |
| `model.c`, `model.h` | adaptive 15-bit CDF models |
| `models.c`, `init_cdf.h`, `init_cdf_a8.h` | the models' layout and trained initial CDFs |
| `fx_tables.h` | fixed-point tables (window slopes, IMDCT rotations, FFT twiddles) |
| `mule.h` | constants and API |

Build with `-DMULE_DEC_V5_ONLY` (format v5 only, what the encoder writes: the paths and tables of
older formats left out), `-DMULE_NO_MALLOC` (`mule_dec_init` in caller-provided memory of at most
`MULE_DEC_STATE_MAX` bytes) and `-DMULE_FFT_MEM_EXTERNAL`: the IMDCT's FFT works in HIFIACC's own
memory (`mule_dec_set_fft_mem`, 4 KiB less state, no copy), `mule_dec_set_fft()` plugs HIFIACC in
(`hifi/codec_mule.c`); the IMDCT's rotations are those of `fft_tw2048` / `fft_tw256`.

License: MIT (`LICENSE`).
