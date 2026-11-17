# ECHO MINI new firmware

[![check](https://github.com/berettavexee/echo-mini-newfw/actions/workflows/check.yml/badge.svg)](https://github.com/berettavexee/echo-mini-newfw/actions/workflows/check.yml)

**An alternative firmware for the SNOWSKY ECHO MINI music player**, written from scratch.
It plays more formats than the stock firmware — Opus, Ogg Vorbis, Musepack, WavPack, ALAC and more —
with gapless playback and ReplayGain.

![The play screen](docs/manual/play-screen.png)

## What it does

- **Formats**: WAV, AIFF, FLAC, MP3, Ogg Vorbis, Opus, AAC and ALAC (M4A), Musepack, WavPack,
  and MULE (a lossy codec made for this player, `mule-audio`); any sample rate from 8 to
  192 kHz, played as it is.
- **Gapless playback** and **ReplayGain** (album, track or auto, with a preamp).
- **Folder browser** with long names, on the internal memory and the microSD card (FAT32 or
  exFAT). Play a whole folder tree, in order or shuffled. Long lists scroll faster when a
  volume key is held, then letter by letter.
- **Music library** by its tags: artists, albums, years, genres, all songs; built on the player
  (about 3 minutes for 18,000 tracks, then seconds when nothing changed), the internal memory
  and the microSD card together.
- **Play queue** kept on the internal memory: play next, add to the end, a screen to see it;
  resumed after a power off.
- **Interface**: one header on every screen (clock, what plays, play mode, volume, battery as an
  icon, a percent or the music left), a grouped main menu with icons, an Information page,
  screens drawn without flicker.
- **Settings**: brightness, screen timeout, sleep timer, power off when idle, start-up behaviour.
- **Languages**: English, French, Japanese, Simplified Chinese (partial); translations are gettext
  PO files, see [docs/TRANSLATING.md](docs/TRANSLATING.md).
- Resume where you stopped, seek, clock, USB disk mode, low-battery warning, charging screen.
- **USB sound card** for a computer or a phone: 16, 24 or 32 bits, 44.1 to 192 kHz,
  asynchronous (bit-perfect with Linux; Android and iPhone play, see `docs/USB_AUDIO.md`), with
  headset-style remote keys for the computer's player (play/pause, next, previous).
- **Robust**: a fault is recorded on the internal memory and shown at the next start; the HiFi
  core is restarted by itself after a fault or a hang (the track goes on); a watchdog restarts
  a frozen player.
- **Not there (yet)**: equaliser, favourites, lyrics, covers.

## Before you install

- This is **unofficial**: install at your own risk. Keep a stock image on the player and
  learn the recovery mode first (see the manual).
- It is made and tested for the **8 GB model** only (the 512 MB model is not supported).
- The interface is simple. The project began as a test bench for codecs, gapless playback and
  ReplayGain, which could not be added by patching the stock firmware. For a more polished
  custom firmware, look at [RECHO](https://recho.atzkey.workers.dev/).

## Getting started

1. Download `NEWFW106.IMG` from the [latest release](https://github.com/berettavexee/echo-mini-newfw/releases/latest).
2. Follow [Installing](MANUAL.md#installing) in the manual.
3. The [manual](MANUAL.md) shows the keys of each screen.

## How it is made

The firmware runs on the main core of the player's chip (Rockchip RKNanoD), with our own
audio decoders on its second core, the HiFi core ("core B"). It was built by studying the
official firmware V3.9.0, and contains no code from it, from the Rockchip SDK, from ReChord
or from RECHO. The full study, in French, is in [`ETUDE.md`](ETUDE.md).

## Supported formats and core B load

Our decoders run on the HiFi core (core B), whose clock follows the load in steps of 50, 57, 67,
80, 100, 133 and 200 MHz (the step that keeps the load near 75 %). Measured on the device from
the logs (versions 0.73 to 0.93), whole tracks, screen off; since 0.85, parts of the FLAC, MP3,
Vorbis, AAC, Musepack and (0.101) ALAC decoders run on the chip's accelerators (`docs/HIFIACC.md`, `docs/MP3ACC.md`):

| Format | Material measured | Core B, mean (clock step) | Decoder |
|---|---|---|---|
| WAV, AIFF | 16 bits, 44.1 kHz | 1 MHz (50 MHz) | ours (`codec_pcm.c`) |
| AIFF | 24 bits, 48 kHz | 8 MHz (50 MHz) | ours |
| AIFF | 24 bits, 96 kHz | 16 MHz (50 MHz) | ours |
| FLAC | 16 bits, 44.1 kHz (640-1,050 kb/s) | 9-12 MHz (50 MHz) | dr_flac, LPC prediction on HIFIACC (0.85) |
| MP3 | 130-320 kb/s, 44.1 kHz | 20-25 MHz (50 MHz) | PacketVideo (AOSP), synthesis on SYNTH (0.87) |
| Ogg Vorbis | 110-200 kb/s, 44.1 kHz | 29-36 MHz (50 MHz) | Tremor (lowmem), IMDCT on HIFIACC's FFT (0.88) |
| Opus | 130-145 kb/s, 48 kHz | 50-55 MHz (67-80 MHz) | libopus 1.5.2 |
| AAC-LC (M4A) | ~125 kb/s, 44.1 kHz (iTunes) | 23 MHz (50 MHz) | PacketVideo (AOSP), IMDCT's FFTs on HIFIACC (0.92) |
| ALAC (M4A) | 16 bits, 44.1 kHz, mono | 5 MHz (50 MHz) | ours, derived from Apple's; its predictor on HIFIACC (0.101) |
| ALAC (M4A) | 16 bits, 44.1 kHz, stereo | 9-10 MHz (50 MHz) | ours, derived from Apple's; its predictor on HIFIACC (0.101) |
| ALAC (M4A) | 24 bits, 96 kHz, stereo | 27 MHz (50 MHz) | ours, derived from Apple's; its predictor on HIFIACC (0.101) |
| Musepack | SV7 and SV8, ~180 kb/s, 44.1 kHz | 10-11 MHz (50 MHz) | libmpcdec, synthesis on SYNTH (0.93) |
| WavPack | 16 bits, 44.1 kHz: fast, normal, high, very high | 27, 33, 45, 58 MHz (50-80 MHz) | libwavpack 5.9.0, decorrelation in Thumb-2 assembly (0.106) |
| WavPack | 24 bits, 96 kHz: high, very high | 111, 141 MHz (200 MHz) | the same |
| WavPack | 24 bits, 192 kHz: fast, normal (high and very high: refused, too heavy) | 145, 174 MHz (200 MHz) | the same |
| MULE | 120-180 kb/s, 44.1 kHz | not measured on the device yet (estimated 90-110 MHz: 33 M instructions/s at core B's 2.65-3.4 cycles per instruction) | mule-audio's fixed-point decoder, IMDCT's FFT on HIFIACC |

The load rises for a moment at the start of a track and after a seek (the top step until the
DAC ring is full). Details and the test conditions: `ETUDE.md` (§52 to §61, accelerators §66 to §77). Sample rates from 8 to
192 kHz are played as they are (§60).

## Layout

| Path | Content |
|---|---|
| `ETUDE.md` | the study (in French): hardware, boot, cores, codecs, every version and its tests |
| `MANUAL.md` | user manual: screens, keys, messages, formats, installing |
| `ROADMAP.md` | what is done, waiting for a test, to do, ideas, known limitations |
| `fw/src/` | main-core firmware (C) |
| `fw/hifi/` | HiFi-core runtime and codec glue |
| `fw/tools/` | image builder, emulator (`emu_fw.py`, Unicorn) and its tests (`emutest.py`), test set builder (`mktestset.py`), test disk and exFAT image builders, log reader, latency report (`perfreport.py`) |
| `fw/tools/fuzz/` | fuzzing bench for the decoders and file readers (ASan, UBSan, coverage-guided): see `docs/FUZZING.md` |
| `docs/` | `FUZZING.md` (the fuzzing bench and its findings), `HIFIACC.md` (the RKNanoD audio accelerator: registers, sequence, pitfalls), `MP3ACC.md` (the SYNTH and Imdct36 MP3 accelerators), `CS43131.md` (the DACs: wiring, start-up sequence, the firmwares compared), `USB_AUDIO.md` (the USB sound card: profiles, feedback, limits, pitfalls, hosts tested), `BATTERY.md` (battery life version after version: voltage curves and runs), `LIBRARY.md` (the library's index file and its views), screenshots of the manual |
| `fw/font/` | Fusion Pixel 12 px (SIL OFL 1.1) |
| `third_party/` | libopus 1.5.2 (decoder-only variant), Tremor lowmem (patched), AOSP pvmp3dec and pvaacdec, Apple ALAC decoder, libmpcdec |
| `tools/` | reverse-engineering helpers used for the study (they expect the stock image, and `rknanofw.py` in `ref/`: a local link to the study's directory, not published) |

## Build

    cd fw && make

Needs `arm-none-eabi-gcc` and Python 3. Output: `fw/build/HIFIEC70.IMG`, installed from the
device's own firmware menu or the loader's USB mode. See `fw/README.md`.

## Acknowledgments

More ambitious custom firmware projects exist for this player, and are worth a look:
- **[RECHO](https://recho.atzkey.workers.dev/)** by atzkey: a from-scratch firmware for the ECHO
  MINI (gapless playback, improved navigation, files in name order).
- **[ReChord](https://github.com/brnomt/ReChord)**: a from-source custom firmware for the ECHO
  MINI, in progress.
- **[EchoPod](https://github.com/BasilSkyWalk/echopod)** by BasilSkyWalk: a replacement firmware
  built around a music library made on the player (iPod-style Cover Flow, favourites, M3U
  playlists, Up Next), with Bluetooth output and a USB DAC mode.

This project is independent from all three and shares no code with them (but I will be happy to share).

## Licenses

Our code is under the [MIT License](LICENSE). The third-party code and the font it includes keep
their own licenses (BSD-3-Clause, Apache-2.0, public domain / MIT-0, SIL OFL 1.1): see
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md), which lists them with their copyright holders
and where to find each license text.
