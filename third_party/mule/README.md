# MULE decoder (fixed point, for core B)

The decoder of MULE, a lossy music codec designed for this player (stream format v2, specified
in the mule-audio repository's `spec/FORMAT.md`): an MDCT codec (2048/256 blocks, 44.1 kHz,
stereo) with per-band energies, explicit allocation, 8-state trellis-coded quantization and
adaptive rANS coding, in Ogg (`MULEHead`, `MULETags`, then audio packets).

Copied unmodified from mule-audio, commit d484f40 (`core/`): only the decoder's files.

| File | Content |
|---|---|
| `decfx.c` | the fixed-point build of `dec.c` (`MULE_FIXED`): `mule_decfx_*`, int16 output, no floating point, no libm |
| `dec.c` | the decoder (stream syntax, reconstruction, IMDCT through an n/4-point FFT, synthesis) |
| `model.c`, `model.h` | adaptive 15-bit CDF models |
| `models.c`, `init_cdf.h` | the models' layout and trained initial CDFs (table 2) |
| `fx_tables.h` | fixed-point tables (window slopes, IMDCT rotations, FFT twiddles) |
| `mule.h` | constants and API |

Build with `-DMULE_NO_MALLOC` (`mule_decfx_init` in caller-provided memory of
`mule_decfx_size()` bytes, about 48 KiB). `mule_decfx_set_fft()` plugs HIFIACC in
(`hifi/codec_mule.c`); the IMDCT's rotations are those of `fft_tw2048` / `fft_tw256`.

License: MIT (`LICENSE`).
