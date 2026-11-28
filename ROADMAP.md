# Roadmap

State of the ECHO MINI new firmware, kept up to date with each version. The details of every
step (design, measurements, tests) are in `ETUDE.md` (in French), by section (§).

Last update: 2026-11-15, version 0.106 (WavPack; long lists scrolled faster, by initials; BACK
in a pause keeps the pause).

## Done, validated on the device

| Feature | Since | ETUDE |
|---|---|---|
| Firmware installer from the main menu | 0.1x | §11 |
| Playback of WAV, FLAC, MP3, Ogg Vorbis and Opus with our own decoders on the HiFi core | 0.4x | §19-§27 |
| Folder browser with long names (UTF-8), folders first, natural order | 0.4x | §25 |
| Play queue (folder, or everything under a folder), modes: in order, repeat all, repeat one, shuffle | 0.4x | §25 |
| Resume after power off (folder, track, position, volume, modes), also on the card | 0.4x, 0.58 | §25, §38 |
| USB mass storage of the internal memory (read only or read/write) | 0.4x | — |
| Real-time clock and its setting screen | 0.48 | §28 |
| Power saving in pause (parked track, clocks on the crystal, power off after 10 min) | 0.49 | §30 |
| Seek on the bar (VOL+ and VOL- together); fast seek in Ogg files | 0.50, 0.89 | §31, §75 |
| Gapless playback, the next track queued behind the end of the current one | 0.51 | §32 |
| Sample-rate changes between tracks without freezing the screen | 0.52 | §33 |
| Reliable keys (loose contacts filtered), volume on release, end of the queue | 0.53, 0.54 | §34 |
| ReplayGain album / track / off (FLAC, Vorbis, Opus R128, MP3 ID3v2, APEv2, iTunes), track gain shown on yellow | 0.55, 0.59 | §35 |
| Internal memory (FAT32) and microSD card (FAT32 or exFAT), card insertion and removal | 0.58, 0.66 | §36-§38, §45 |
| Flicker-free drawing | 0.60 | §39 |
| Low battery: warning, power off, refusal to start; battery gauge from a measured discharge (about 15.5 h of playback; runs per version in `docs/BATTERY.md`) | 0.64, 0.84 | §43, §61, §65 |
| Empty files greyed, damaged files skipped, a "Cannot play" screen: what went wrong (the reason of a refusal) and what to do | 0.65-0.67, 0.94 | §44, §46, §78 |
| Charging screen (cable in at power on, or Power held with the cable in) | 0.68, 0.69 | §48 |
| Core B's RAMs without the wait state (about 22 % less load) | 0.73 | §51-§52 |
| AIFF and AIFF-C (uncompressed), in the WAV image; tags after the samples read in WAV and AIFF | 0.74 | §53 |
| AAC-LC in M4A: PacketVideo decoder, MP4 read on core A, gapless, exact seek, iTunes tags and ReplayGain | 0.75 | §54-§55 |
| ALAC in M4A (16, 20, 24 bits), on the same MP4 reader; our decoder derived from Apple's (half the load) | 0.76, 0.77 | §56-§57 |
| Sample rates from 8 to 192 kHz played as they are (the stock firmware's 15 rates, three PLLs corrected: 176.4 kHz was 0.28 % slow until 0.98); upsampling for unusual rates; the real output rate in the log | 0.78, 0.79, 0.98 | §59-§60, §88 |
| Musepack SV7 and SV8, APEv2 tags, exact seek | 0.80 | §61 |
| Decoders hardened against damaged files; a fuzzing bench (Ogg, Vorbis, Opus, MP3, AAC, MP4, tags, FAT) | 0.81-0.83, 0.91 | §62-§64 |
| The chip's accelerators: FLAC LPC (HIFIACC), MP3 synthesis (SYNTH), Vorbis IMDCT (HIFIACC FFT), AAC IMDCT FFTs (HIFIACC), Musepack synthesis (SYNTH): 28 to 65 % less core B load | 0.85-0.93 | §66-§77 |
| Lists with the position "selected/total" and a scroll bar | 0.90 | — |
| Automatic checks (`make check`, pre-commit hook, GitHub Actions); images reproducible byte for byte; emulator tests in the CI on a shareable test set (CC0 recording) | 0.91, 0.92, 0.99 | §94 |
| Play queue by folders: PLAY held on a tree or the whole card (4,000 folders), shuffle as a permutation of all the tracks | 0.95 | §79 |
| Tags and ReplayGain found after a large cover (Ogg, FLAC, ID3v2: up to 16 MiB) and in an APEv2 tag holding a cover | 0.96 | §81 |
| Settings screen: screen timeout, brightness (backlight PWM), tags or file names, ReplayGain auto and preamp, start-up, sleep timer, power off when idle, swapped volume keys | 0.96 | §81 |
| Brightness in ten perceptual steps (8 to 100 %, about x1.3 a step) | 0.97 | §82 |
| USB sound card: UAC1 at full speed, 16 and 24 bits, 44.1 and 48 kHz, asynchronous with a rate feedback, bit-perfect (tested with Linux) | 0.97 | §84-§85 |
| USB sound card at high speed: UAC2, 16, 24 and 32 bits, 44.1 to 96 kHz, bit-perfect (tested with Linux); UAC1 kept at full speed | 0.98 | §87 |
| USB sound card: 176.4 and 192 kHz in every format (24/32-bit packets every 250 us); phones that ignore the feedback handled with evenly spread corrections; tested with a Pixel 6a and an iPhone | 0.99 | §90, §92, §93 |
| Pop-free power-down of the DACs (CS43131 datasheet sequence) at the long pause and the stop | 0.99 | §91 |
| Tags after a big cover: M4A over 512 KiB, Ogg comment headers up to 64 MiB (a 17.9 MB cover: tags in 1.4 s, read during the track before, no gap) | 0.100 | §96 |
| Plain error messages beyond playback: installer (incomplete, too large, damaged, battery), microSD card (not responding, needs FAT32 or exFAT), USB disk screen | 0.100 | §96 |
| A queue made by PLAY held (a tree, the whole card) resumes after a power off, same track, same shuffled order (18,257 tracks in 1,396 folders walked again in 2.4 s) | 0.100 | §96 |
| USB sound card as a headset remote (HID): PLAY play/pause, VOL+ or VOL- twice next or previous, MENU the remote on and off (kept); tested with VLC and YouTube on Linux | 0.100 | §95 |
| USB sound card: the Power key (screen off and on; held 2 s, the card left, then the power off) | 0.100 | §95 |
| ALAC's adaptive predictor on HIFIACC (orders 3 to 30; checked against our decoder on the device): core B at 9.5 MHz on 16-bit ALAC instead of 35; the end of Imdct36 and SYNTH as pending IRQs | 0.101 | §113-§116 |
| The clock shown or hidden (Settings, the line Clock) | 0.102 | §120 |
| Pause when the headphones are unplugged (the last plug out; plugging back does not play; checked with the 3.5 mm and 4.4 mm plugs) | 0.102 | §119 |
| A track saved paused at position 0 comes back paused, and a track resumed at power on opens the play screen (pull requests #9 and #1, CHEYAN) | 0.100, 0.101 | — |
| The browser's selected row scrolls when its name is too long, a file or a folder (pull request #8, CHEYAN) | 0.100 | — |
| Steady battery percent (the mean of a minute of readings; checked over a 14.6 h session to an empty battery) | 0.97, 0.102 | §82, §115 |
| Music library: the index built on the player (18,003 tracks in 3 to 4 min, "no change" in 3 s), Library first at the top level (Artists, Albums, Years, Genres, All songs), the card's tracks with the card that was read, kept when it cannot be read at an update | 0.103 | §126-§127, §129 |
| Play queue on the internal memory (NEWFWQ.DAT, 24,576 tracks): resumed at once, the queue mode (VOL+ and VOL-: PLAY next, MENU add), the Play queue screen; a card's tracks never read on another card | 0.103 | §128-§129 |
| Interface languages (gettext PO files, catalogues in the image, the Language setting): English, French, Japanese and Simplified Chinese (partial) | 0.101 | §112 |
| More room in core A's RAM: the font's tables read from the internal memory through a 2-way glyph cache, the log's formats kept in the image (lines made when written out) | 0.104 | §131-§133 |
| The screen drawn by DMA: text drawn into RAM strips (a line laid out once, only the glyphs' pixels written), sent to the panel by DMAC1 while the next strip is drawn, the CPU as a fallback; the play screen's full redraw from 13.4 to 8 ms of core A, its partial one from 3.9 to 2.7 ms | 0.104 | §134-§136 |
| Code overlays: the USB code (disk and sound card, 13.6 KiB) loaded from the internal memory into the directory listing's buffer for a USB session; code room from 29 to 42 KiB; the overlays' rules checked at each build (`tools/ovlcheck.py`) | 0.104 | §137 |
| The keys read in the SysTick interrupt (the ladder sampled every 2 ms, the battery every 100 ms, the ADC never waited for): a press while the loop is held is taken after it instead of being lost; checked on the device (every key, chord, long presses, repeats) | 0.105 | §140 |
| One header on every screen (title, n/N, clock, play state and mode icons, volume, battery as an icon, a percent or the music left), a folder ends with ">", the play screen with the track's number and the time left, every screen drawn without flicker (checked by the emulator's panel model) | 0.105 | §144, §147-§148, §150 |
| The files' top level: Library, Internal memory, SD card with icons, the library's tracks and each volume's free space (counted at the library's update, kept across power-offs), the card greyed without one; BACK there opens the main menu | 0.105 | §149, §152 |
| The main menu grouped with icons, USB inactive without the cable, System (Information, system screen, installer, loader mode) | 0.105 | §151-§152 |
| WavPack (`.wv`): lossless and hybrid, every mode, 8 to 32 bits and floats, mono or stereo, APEv2 tags; libwavpack 5.9.0 with its decorrelation in Thumb-2 assembly; exact to the bit against FFmpeg; a file too heavy for core B (24/192 in high or very high) refused with its reason | 0.106 | §156-§157 |
| Long lists scrolled faster: VOL held moves a row, then a screen after 1.5 s, then an initial after 3 s (a big letter shown, the library's sort followed, no wrap while held); BACK in a pause keeps the pause (the start of the track, or the track before) | 0.106 | §154-§155 |
| The library's Albums list by album name (an index section `ALBN`; its fast scroll by the albums' initials); an artist's albums by year, the oldest first, then by name; an index of 0.106 built again at the next update | 0.107 | §159 |
| Damaged Musepack and ALAC files cannot crash the decoders (found by fuzzing FLAC, ALAC and Musepack) | 0.105 | §146 |

## The rework (0.99r1-r37, merged in 0.100)

How the work is shared between the two cores, redone in seven steps, each checked in the
emulator then on the device (ETUDE §97-§109): measures of the audio path; one main loop and a
stack of screens; a storage task (tags read ahead, the tree walked while the music plays); core
B writes the PCM ring the DMA reads; the input ring in segments (chained tracks and seeks opened
while the loop goes on, gapless checked sample for sample); finer clock rules for core B; a
fault record, core B restarted after a fault or a hang, a watchdog. Margins: a 500 ms stall of
core A causes no underrun in MP3, Vorbis or AAC; WAV 24/192 stands about 150 ms. The long
session on the normal image is done (0.99r37, 14.6 h to an empty battery: no watchdog reset;
the one fault record was the pause bug fixed in 0.101, §115). What is left of it is under "To
do".

## Version history

One line per version; the measurements are in `ETUDE.md`.

- 0.61-0.63: the stock codec modules removed; quality pass; user interface split into modules,
  key and plug events (§40-§42).
- 0.64: low battery: warning, power off under 3,300 mV, refusal to start under 3,350 mV (§43).
- 0.65-0.67: empty and damaged files; a "Cannot play" banner (§44, §46).
- 0.66: the microSD card set up again after the USB, installer and system screens (§45).
- 0.68-0.69: charging screen (§48).
- 0.70: MP3: PacketVideo's ARM assembly ported to Thumb-2 (8 % fewer instructions) (§49).
- 0.71: no 24 MHz fallback after an early install (§50).
- 0.72: core B's RAM wait state switched with the clock: **failed** the endurance test (core B
  faults); switching the wait state while core B runs was the cause (§51).
- 0.73: core B's RAMs without the wait state at every level, never switched (§52).
- 0.74: AIFF and AIFF-C (§53).
- 0.75: AAC-LC in M4A (§54-§55).
- 0.76-0.77: ALAC in M4A, then our own ALAC decoder (§56-§57).
- 0.78-0.79: unusual sample rates upsampled, then the DACs' 15 rates from 8 to 192 kHz (§59-§60).
- 0.80: Musepack SV7 and SV8 (§61).
- 0.81-0.83: Vorbis, MP3 and AAC hardened; the fuzzing bench (§62-§64, `docs/FUZZING.md`).
- 0.84: battery gauge from the measured discharge; warning at 3,425 mV (§65).
- 0.85-0.86: FLAC LPC on HIFIACC (§66-§67, `docs/HIFIACC.md`).
- 0.87: MP3 synthesis on SYNTH (§68-§71, `docs/MP3ACC.md`).
- 0.88: Vorbis IMDCT on HIFIACC's FFT; underrun counters per track (§73-§74).
- 0.89: fast seek in Ogg files (§75).
- 0.90: list position and scroll bar.
- 0.91: quality pass, `make check`, pre-commit hook; FAT fuzzing target (9 million runs, no
  defect).
- 0.92: AAC IMDCT FFTs on HIFIACC; GitHub Actions; first release (§76).
- 0.93: Musepack synthesis on SYNTH; fix: Musepack files did not open in 0.91 and 0.92 (§77).
- 0.94: expressive error messages: the reason of a refusal from the codecs and the MP4 reader,
  what to do, an `error:` log line (§78).
- 0.95: the play queue by folders, no longer 400 tracks: PLAY held on the whole card (515 tracks,
  35 folders, 60 ms on the device); shuffle as a permutation of all the tracks (§79). The
  emulator about 2.5 times faster (SYNTH in numpy, the idle loop and lcd_fill shortcuts, --ms)
  (§80).
- 0.96: the settings screen (screen timeout, brightness by PWM, tags or file names, ReplayGain
  auto and preamp, start-up, sleep timer, power off when idle, swapped volume keys); shuffle
  starts from the track chosen; fixes: tags after a cover of 512 KiB or more (Opus whose
  comments put the picture in the middle) and Musepack tags with a cover were lost (§81). New
  emulator scenarios: a real album's ReplayGain, a library of 18,260 tracks in 1,396 folders,
  large covers; two scenarios at a time at most.
- 0.97: brightness in perceptual steps, steady battery percent (§82); the USB sound card: UAC1
  at full speed, asynchronous, then on the USB interrupt (§83-§86).
- 0.98: the USB sound card in UAC2 at high speed, 44.1 to 96 kHz in 16, 24 and 32 bits (the RX
  FIFO stays at 147 words: no larger packets) (§87); 176.4 kHz played 0.28 % slow since 0.16
  (the stock firmware's PLL beyond its VCO's range), now exact; the output rate measured in the
  log, the 15 rates checked (§88).
- 0.99: the main PLL's VCO moved from 400 MHz, the bottom of its range, to 1.2 GHz (still
  400 MHz out), the core clock measured against the crystal (§89); the USB sound card on phones:
  a Pixel 6a and an iPhone ignore the feedback in every format, now detected and corrected one
  frame at a time (§90, §92); a false pause fixed; 176.4 and 192 kHz in every format, 24/32-bit
  packets every 250 us (§93); pop-free DAC power-down (§91); docs/USB_AUDIO.md, docs/CS43131.md.
- 0.100: the rework (§97-§109): one main loop and a stack of screens (the screen wakes without
  a 120 ms block), a storage task (the next track's tags read ahead, the tree walked while the
  music plays), core B writes the PCM ring the DMA reads (96 KiB of SYSRAM freed), the input
  ring in segments (a chained track and a seek open while the loop goes on, gapless checked
  sample for sample), the card mounted at power-on, finer clock rules for core B and its load
  in 24-bit WAV halved, a fault record, core B restarted after a fault or a hang, a watchdog;
  from `main` since 0.99: the sound card's remote and Power key, plain error messages, the
  resume of a tree queue, tags after big covers, pull requests #2 #7 #8 #9 #10 (§95, §96); the
  installer with long names (§110).
- 0.101: interface languages (gettext PO files, catalogues in the image, the Language setting:
  French, Japanese and Simplified Chinese, from pull request #1) (§112); the resume after a
  pause fixed (core B was not woken since 0.99r28, then read the pause as sound played)
  (§115); ALAC's predictor on HIFIACC, core B 3.7 times lighter on ALAC (§113-§116); the
  accelerator benches and their emulator models (§113-§114); docs/BATTERY.md (§115).
- 0.102: pause when the headphones are unplugged (§119); the clock shown or hidden (§120); the
  album artist, genre, year and disc read from the tags, for the library (§121-§122); the
  library's index format, PC tool and reader, and the creation of its file by the firmware,
  tested but not used yet (§123-§124); the emulator's tests in parallel (§118); a double press
  of BACK documented.
- 0.103: the music library (§126-§129): the index built on the player (the index before in RAM,
  reads and writes in runs, BACK held stops it), the views (Library first: Artists, Albums,
  Years, Genres, All songs), the play queue kept in NEWFWQ.DAT (the queue mode, the Play queue
  screen, resumed at once), the microSD card (its serial in the queue and the index, the update
  offered for another card, an unreadable card's tracks kept); read errors logged once.
- 0.104: room in core A's RAM (§131, §133): the font's tables on the internal memory behind a
  2-way glyph cache, the log by tokens (its formats kept in the image); the screen by DMA
  (§134-§135: strips in RAM sent by DMAC1 into the VOP's FIFO, the VOP set-up read in RECHO's
  image, the CPU as a fallback); the glyphs laid out once, only their pixels written, text
  twice as fast (§136); the first code overlay, the USB code over the directory listing, with
  its checks at each build (§137); a quality pass (§138).
- 0.105: a new interface (§145, §147-§152): one header on every screen, the battery shown as
  an icon, a percent or the music left, the volume in the header; the files' top level with
  the volumes' free space; the main menu grouped (USB and System submenus, an Information
  page); every screen drawn without flicker; the keys read in the SysTick interrupt (§140);
  core A at 100 MHz with the screen off, no gain on the battery (§141); the fuzzing fixes in
  libmpcdec and the ALAC decoder (§146); the emulator's tools: the ELF check, the panel's
  flicker count, the disk reads by phase, foreign firmwares (§144).
- 0.106: WavPack (§156-§157): libwavpack 5.9.0's decoder on core B, its ARM assembly ported
  to Thumb-2, files too heavy for core B refused with their reason; the fast scroll of long
  lists by initials and BACK in a pause (§154-§155); the System and Play queue icons aligned.

## To do

- MULE (`.mule`, §160-§163): integrated, bit-exact in the emulator, format v5 only since §163;
  on the device (test image 0.106mu2, §163): core B 53 MHz on average (67-80 MHz steps), no
  underrun, seeks, tags and gapless right. The FAT errors reported after the 0.106mu1 and
  0.106mu3 sessions were only the volume's dirty bit (`fsck.vfat`, §163).

- Left from the rework (§97-§109):
  - the screens that stop the music (USB, install, sound card, system) still in loops of their
    own;
  - still blocking the loop (keys pressed meanwhile are no longer lost since 0.104k1): a folder
    opened by the browser, a card put in during playback (mounted at its first use, up to
    253 ms);
  - at 176.4 and 192 kHz the clock rules swing between 50 and 80 MHz (10 changes a track, the
    ring kept over half); a DMA copy from SYSRAM would save about 5 MHz more there (§108);
  - ideas from the other projects (§98): still screens not redrawn and the loop in WFI
    (EchoPod), cold code built for size (Podium);
  - the next track prepared in the input ring without restarting core B: left out (nothing
    audible to gain today) unless a need shows.
- Memory (§131, §137): when a new feature needs room, the next overlays: the library's build
  and the installer, then the settings screens; they need a region of their own in the code
  window (it only pays from two overlays on). The English strings of the interface (about
  8 KiB, their translations are already read from the image) could move to the internal memory
  too. The browser's scroll is now bound by the bus to the panel (§136).

- Fuzzing targets for FLAC (dr_flac), ALAC and Musepack (§64); more varied seeds for the FAT
  target (its coverage stops growing after 20 minutes).
- The accelerators (`docs/HIFIACC.md`, `docs/MP3ACC.md`): mapped from the stock modules but not
  yet checked on the device (§113): HIFIACC's APE filters (module 80), the FIFOs without DMA,
  Imdct36's mode 1 (saturates). Still unknown: the 64-bit MAC (no stock module uses it), the
  interrupt line of HIFIACC or DMAC2 (core B could sleep through long LPC blocks, §116). Done:
  LPC, FFT, SYNTH, the ALAC filter, Imdct36's end (IRQ 7, §116).
- Actions on the plug events (to be proposed and agreed first):
  - a USB screen to mount the internal memory or the card, read only or read/write.
- USB access to the microSD card (step S5 of §36).
- USB sound card (done so far: the table above; history in `docs/USB_AUDIO.md`, §83-§93):
  - entered from the USB screen when the cable comes in (the main menu only today);
  - HID media keys (done, §95): to check with Windows, macOS, Android and iOS hosts; the
    MENU redraw of the remote's line holds the loop 13 ms (harmless, the packets come in by
    interrupt; a smaller redraw would do);
  - a screen with the format received, the rate fed back, an "untouched stream" mark and two
    VU meters, one per channel (a silent channel shows at a glance); power saving off in this
    mode (USB-powered);
  - phones: the Pixel 6a and the iPhone ignore the feedback (handled since 0.99, §92); on the
    Pixel, check the offload (`adb shell dumpsys media.audio_flinger`) and try a commercial
    asynchronous DAC; reported to Google: https://issuetracker.google.com/issues/579970942;
  - power: 500 mA declared with a computer (charging while playing), 100 mA with a phone,
    which may refuse more (iPhone); how to tell them apart is still open;
  - Windows: no host at hand, to be reported by users;
  - later: DSD over PCM (DoP), if the link to the CS43131 allows it; a composite device, sound
    card and mass storage at once.
- A diagnostics, telemetry and remote-control module over the USB link with the PC, to automate
  the tests on the device: read the log and the state live (playback, buffers, core B load,
  battery, keys), send key events and commands (play a file, seek, change a setting), and run
  scripted test sequences from the PC (a vendor USB interface or a second function beside the
  mass storage, to be designed).
- The charging lift: the voltage read while charging, against the same charge without the
  cable, over a logged charge, for a correction of the percent shown while charging (EchoPod
  takes 50 mV off; 0.97 only stops at 99 %).
- Key lock: a special key combination locks and unlocks the keys, against accidental presses
  in a pocket or a bag (the combination, what stays active when locked and what the screen
  shows to be proposed and agreed first; the key events of keys.c make it a filter in one
  place).
- The emulator (`fw/tools/emu_fw.py`, `fw/tools/emutest.py`, `work/emu/scenarios.py`). Done
  (§94, §96): installer tests with power cuts, self-checking scenarios and a CI step (`boot`,
  `play-wav`, `play-flac`, `install-badcrc`, `set-ci`, Musepack SV8 in the test set), a clock
  from the instructions run (`--cycles`) with TIMER1 on both cores, eMMC and microSD latency
  (`--mmc-lat`, `--sd-lat`), the eMMC's fitted on the device and the default with `--cycles`
  (an install within 7 %; the default mode's clock suits behaviour, not durations), the
  HIFIACC DMA chain; with the rework: core B's SysTick and the DMA position it reads, core B
  run at its clock (`--b-cpi`, its load measurable), the PCM ring's fill traced
  (`--ring-trace`), a card mounted at power-on (`sd-boot`) (§103-§107). To do: fit `--sd-lat`
  (the device walks 18,257 tracks on the card in 2.37 s, mounts it in 253 ms), which needs a
  card image of that size (1 below). Ideas from the other projects' emulators (Podium,
  EchoPod, ReChord; ideas only, their code is GPL-3), by usefulness:
  1. volumes generated on demand (a sparse disk whose files, valid FLAC frames, are made when
     read): libraries larger than the PC's RAM, cluster sizes (512 bytes), the files a Mac leaves
     (Spotlight, fseventsd, `._` files);
  2. ~~sector reads counted by phase~~: done (§144, "-- eMMC reads:" FAT, folders, files,
     firmware, other); bounds per test still to set;
  3. ~~a finer panel model~~: done (§144): full redraws, the first frame's time, flickers
     counted (test `charge-screen`); left: the flickers of screen changes and of the list's mark
     column (`browser.c` `draw_row`), to fix on a proposal;
  4. ~~a check that the ELF matches the image~~: done (§144, `--check-elf`, once in emutest);
  5. a simulated USB host (enumeration, bulk and isochronous transfers, feedback, the HID
     reports), to test the USB disk and the sound card without the device (today `uac-power`,
     `uac-back` and `usb-disk` only enter and leave their screens: 0.103o1's USB disk fault,
     §137, showed only on the device);
  6. later: an interactive mode (a live window, the PC's keys), QEMU for the whole image (speed).
  Also done (§144): `--foreign`, another firmware without an ELF (RECHO 0.10.1 runs: its
  screens, keys and files, its core B not run), for comparisons.
- The interface, next steps (§145; 1, 3, 6 and 7 done in 0.104u1, §147; 5 in 0.104w1, §149;
  4 in 0.104m1, §151): a bar of the keys' actions at the bottom, also for short messages (2); a
  larger text needs a second font (Fusion Pixel has only 12 px).
- Output and DAC settings (CS43131 registers, little code each):
  - headphone gain low / high (low suits sensitive in-ear monitors);
  - volume limiter (an adjustable ceiling);
  - digital filter of the DAC (the stock firmware offers fast or slow roll-off, minimum or
    linear phase, and no oversampling). `PCM_FILT_OPT` (`0x090000`): bit 7 slow/fast, bit 6
    phase-compensated/low-latency, bit 5 NOS, with the datasheet's pop-free NOS sequence
    (§5.9); we write `0x02` today (fast, low latency, high-pass on). Audio Science Review's
    review of CS431xx devices ("On the distortion of Cirrus Logic CS431xx based devices",
    2025) found a level-dependent distortion rise (the "Cirrus hump", up to about 0.06 %) on
    several CS43131/CS43198 products, blamed on the chip's DRE; NOS mode is reported to avoid
    it. Whether the ECHO MINI shows it is unknown (needs an audio analyser). The DRE itself is
    not documented (`DRE_EN` is named only as a test condition in the datasheet), so it is not
    touched. NOS costs treble (−3 dB near 0.44 Fs) and leaves the images above Fs/2 unfiltered:
    a choice left to the listener, off by default;
  - left/right balance (the stock firmware corrects each DAC, ETUDE §3.5).
- Music features of the stock firmware:
  - media library: done in 0.103 (§121-§129, the table above); left: the folders played with
    PLAY held could keep their queue in NEWFWQ.DAT too; one card at a time;
  - favourites: add / remove a track, a list of them;
  - lyrics: synchronised `.lrc` files shown on the play screen;
  - folder jumping: at the end of a folder, go on with the next one;
  - key layouts: modes, volume on short or double press (swapped volume keys: 0.96).
- Settings and system:
  - settings: a text file on the internal memory to set them from a computer (they are kept in
    the resume state's sector today, §81); a default play mode;
  - an information screen: version, supported formats, free space on the internal memory and
    the card;
  - delete a file from the browser (needs writing to FAT32 and exFAT: read only today);
  - format the internal memory or the card, reset the settings;
  - interface languages (done in 0.101, §112): a native review of the Japanese and Chinese
    strings proposed since pull request #1 (72 of 153, fuzzy, shown in English), the Weblate
    project, more languages (docs/TRANSLATING.md);
  - colour themes (minor);
  - daylight saving time: the change between summer and winter time (the real-time clock keeps
    local time today, set by hand on its screen, §28).
- To check on the device rather than add: the 4.4 mm balanced output (the plug is detected,
  nothing is specific to it; check by ear, and whether the stock firmware sets the DACs
  differently for it).
- To test on the device: GPIO2_7, GPIO2_16 and GPIO2_17, the Bluetooth module's pins
  (EchoPod `docs/hardware.md`, ReChord `bt_hw.h`): GPIO2_7 powers the module (high = on),
  GPIO2_16/2_17 are UART1 TX/RX (group A). The stock firmware, RECHO 0.10.0 and EchoPod drive
  all three low at boot; we leave them as inputs in their reset state. The datasheet gives
  GPIO2_A7 an internal pull-down (the module stays off) but GPIO2_C0/C1 a pull-up (33-62 kΩ):
  through an unpowered module's inputs that may draw up to about 0.1 mA per pin. A test image
  that drives them low as the others do, then an endurance run against 0.104k1 (same
  playlist); a gain of minutes at most is expected, not hours. RECHO sets no core voltage (no
  register for it in the TRM, no PMIC on I2C, no GPIO switched at run time), so these pins are
  the only boot difference found.

## Ideas, not decided

- Further formats, a distant prospect, only if libraries call for them:
  - DSD (DSF, DFF): native DSD through the I2S and the CS43131, or conversion to PCM;
  - APE (Monkey's Audio, SDK now BSD): the higher compression levels may be too heavy for
    core B (WavPack, lighter, already needs 145 to 175 MHz at 24/192).
  WMA, TTA and MP2 are not considered (rare, or no permissive decoder).
- Tracker modules (Amiga and PC), a distant prospect:
  - MOD, then S3M, with a small permissive player (micromod, BSD); IT (libxmp-lite, MIT) only
    with samples read from the card through a cache;
  - mixing is light; the limit is memory: the samples must stay resident (about 170 KiB free
    in core B's data today; more with the PMU-SRAM and the SYSRAM, which core B reads and
    writes, checked on the device, §102);
  - enough for most MODs, the small S3Ms, few ITs.
- Album covers (skipped today).
- M3U playlists.
- A wired headset remote on the 3.5 mm mic contact (Podium, §98).
- A spoken "battery low" instead of the beeps: a short recording in the image (15-30 KiB), made
  with a speech synthesiser whose licence lets us ship the sound.
- AAC: assembly optimisations, not a priority (core B at 23 MHz, the lowest step, since 0.92):
  a Cortex-M3 header for the fixed-point operations (smull/smlal; the decoder's ARMv5TE variant
  uses DSP instructions the M3 lacks), then hand-written Thumb-2 for the hot functions left by
  the QEMU profile (trans4m_freq_2_time_fxp_2 14 %, inv_long_complex_rot 9 %, §54; the FFT, 25 %,
  is on HIFIACC); no reference assembly exists in AOSP for this decoder.
- MP3: the IMDCT on Imdct36 (§70): its end is now known (IRQ 7 pending, §116), but the gain
  would be about 0.2 MHz (MP3 already at 21-23 MHz); not worth it for now.
- AAC in ADTS (`.aac`), a distant prospect: pvaacdec already reads ADTS headers; an ADTS mode in
  codec_aac.c reading the file directly (frames found by their headers, as codec_mp3.c does),
  the `.aac` extension, ID3v2 tags, a length estimated from the bitrate, an approximate seek, no
  gapless (ADTS has no encoder delay), a fuzzing target. None in the library.
- Ogg seek, a distant prospect (§75): core A passes the granule of the page it found to core B,
  which starts on the target's page without decoding the page before for nothing (some 100 ms
  less in Vorbis); Opus keeps an 80 ms pre-roll (RFC 7845). (The ring filled with silence at a
  seek: done in the rework, §103.)
- Bluetooth output, a prospect: the 8 GB model has a Bluetooth module with its own stack,
  powered from GPIO2.7 and driven over UART1 at 115,200 baud with short ASCII commands; GPIO2.0
  and GPIO2.14 route the sound (EchoPod streams to headphones this way, and found that the
  routing pins fake jack plug events). Needs a UART driver, the module's command set, pairing
  screens and the routing of the DAC output.
- Optional codecs built on Helix MP3 and Helix AAC (RealNetworks, RPSL/RCSL licence), a distant
  prospect: about 22 % (MP3) and 12 % (AAC) fewer instructions and 1 to 2 LSB of error instead of
  5 to 7 on the QEMU bench (ETUDE §19.9, §54); PacketVideo stays the default for its licence.

## Known limitations

- A track shorter than 1.1 s is not shown on the play screen (the DAC ring holds 1.1 s).
- HE-AAC (SBR, parametric stereo), AAC in ADTS (`.aac`), multichannel AAC and ALAC, and 32-bit
  ALAC are not played.
- Floating-point WAV and AIFF-C (core B has no FPU), and compressed AIFF-C (u-law, A-law) are not
  played.
- Files of 4 GiB or more are not listed.
- Tags placed after a large cover take longer to read: about 130 ms for an Opus with a 960 KB
  picture before its title (Ogg pages of 4 KiB must all be crossed); tags beyond 16 MiB (64 MiB
  in Ogg) are not read.
- Ogg Vorbis with floor 0 (libvorbis betas of 2000) or with blocks over 4096 samples (no current
  encoder makes them; Tremor lowmem decodes them wrongly) is refused (§62).

## Not planned

- Equaliser.
- The extras of the stock firmware's generic Rockchip SDK base (e-book reader, photos, video,
  dictionary, calculator, FM radio, recording): mostly absent from this hardware (no radio or
  microphone as far as known). Bluetooth exists, see the ideas above.
- Any dependency on the stock firmware image.
