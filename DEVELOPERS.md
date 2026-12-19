# Hyperlands for developers

Hyperlands is built on [Felucca](https://github.com/hugelton/Felucca) 1.8.3. The hardware layer, the voice and
effects framework, the installer and the browser emulator come from there. This page lists what Hyperlands adds
that other FM-1 firmwares can reuse, where it lives, and how it's tested.

Everything here is GPL-3.0-only, like the rest of Hyperlands. You can take any of it into your own project if your
project stays GPL-3.0 and keeps the credits. A few files carry other licences (MONODRONE's code is MPL-2.0;
Felucca-Engines is MIT); see [LICENSING.md](LICENSING.md) and [THIRD_PARTY.md](THIRD_PARTY.md).

Hyperlands' code builds in when the device build sets `FM1SK_UI=1` and `FM1SK_SONG=1` (`tools/build.py`). Felucca's own
host tests build with these off. To build and run the tests, see [BUILDING.md](BUILDING.md) and `tests/run_tests.sh`.

## Ready to reuse

### Circuit bends

`firmware/src/bend.c`. A per-track stage that sits where Felucca's SLICER was, before the track's drive. It offers
15 bends: ADDRESS, DATA, CLOCK, LATCH, REVERSE, STUTTER, WOBBLE, DROPOUT, SHUFFLE, CROSSTALK, OCTAVE, HOWL, BIT ROT,
LOCKUP and BLEED. Each runs on the sequencer's 16th-note clock, so it follows the tempo and swing.

- **Memory:** 8 KB of history per track, kept as mu-law bytes at 22.05 kHz (371 ms), in the SLICER's own buffer.
- **No clicks:** a change of bend fades out and in over 10 ms. CLEAN leaves the signal untouched.
- **No idle cost:** a bend stops working once its input and output have been silent for a second.
- **Tests:** `tests/bend_test.c`, the reference in `tools/bend_ref.py`, and the comparison in `tools/bend_compare.py`.

### Synthesized drum kits

Ten kits synthesized live, with no samples. As samples they would need 1 to 2 MB of flash.

- `firmware/src/sk_voice.c`: **SK-ONE**, matched by measurement to the Casio SK-1's drums. Its tables come from
  `tools/sk_ref.py` through `tools/gen_sk_tables.py`.
- `firmware/src/kv_voice.c`: **ANALOG 80, RHYTHM 78, ELECTRO 09, NEON 84, COLD MACHINE, GLITCH POP, MICRO CUTS,
  INDUSTRIAL and ACOUSTIC**, each with six signature hits of its own. The tables come from `tools/kits_ref.py`
  through `tools/gen_kv_tables.py`.
- `firmware/src/eng_drum.c` plays them: the drum keyboard (one drum per key), and a per-kit output trim
  (`KV_TRIM_Q13`) that keeps every kit level with the synths.
- **Tests:** `tests/sk_test.c` with `tools/sk_compare.py`, including its `--kits` check of every drum against the
  reference.

### A low-noise reverb

`firmware/src/ow_reverb.c`, built in with `FM1SK_REVERB`. It replaces Felucca's ROOM, SPRING and HALL with ROOM,
SPRING, HALL and CLOUD. Its noise floor is about −102 dBFS; Felucca's HALL measured about −69 dBFS, which is audible in
headphones.

- **How it works:** a pre-delay with early reflections, allpass diffusers and a feedback delay network, run in float
  on the FPU.
- **Tests:** `tests/rv_test.c` and `tools/rv_compare.py --check`. The output levels come from `rv_test --cal` and live
  in `ow_reverb_cal.h`.

## Bigger systems to adapt

### Song mode and song storage

- `firmware/src/ow_arr.c` is the arrangement player. It handles sections A–H, up to 32 rows with repeats, per-row
  mutes and drum fills, and END set to STOP, FROM TOP or NEXT SONG, which makes setlists. It maps the song's bars
  onto the sequence's bars as the music plays.
- `firmware/src/ow_song.c` is the song store. It writes "OWS1" song records to 32 slots in the flash area at
  0xA0000–0xDBFFF, as newer generations rather than overwrites. A delete is a newer "OWS0" record, so an old copy never
  comes back. The autosave uses the same record.
- **Tests:** song mode in `tests/ow_test.c`; `tests/song_backup_test.c`; and `tests/song_fixture.c`, which runs the
  firmware's own record code for the web tests.

### Song tools in the browser

`web/hlsong.js` decodes and re-encodes song records, backs up and restores slots, reorders a setlist, and deletes a
slot. It also exports a song as a MIDI file (a track per part, drums on channel 10, the arrangement played through)
and imports a MIDI file onto a saved song's sounds. It works over Felucca's USB backup protocol, which Hyperlands
extends with a delete operation in `firmware/src/editor_backup.c`. `web/make_site.py` inlines it into the installer
page.

- **Tests:** `web/test_songs.mjs` checks it against the firmware's own code.

### Worlds

`firmware/src/ow_worlds3.c` holds five audio-reactive home screens: ETHER, PULSAR, CHROMA, IRIS and HALO. IRIS and
HALO read the mix's spectrum (`sp_update`, from the mix in `fx.c`). They draw into the FM-1's one 240 × 124 strip,
because there's no frame buffer, at about 15 to 18 frames a second.

- **Preview:** `tests/zz_clips.c` records clips of them from the firmware's own drawing code.

### The interface

`firmware/src/ow_ui.c` holds the SEQ page (a piano roll for synths, a 16-step grid for drums), the song view (SONG,
SECTIONS, ARRANGE), PERFORM, the hold views, and GLO's GUIDE page with help on the device. It hooks into Felucca's
`ui_input`, `ui_draw`, `ui_leds` and layer masks. It's a lot of code, so read it for patterns rather than lifting
it whole.

- **Tests:** `tests/ow_test.c`. Run it with `OW_SHOTS=dir` to save every screen as an image.

## What the hardware taught us

- **The 64-bit multiply fault.** Felucca documents it in `firmware/bsp/docs/CPU.md`: inlined 32 × 32 → 64-bit
  multiplies next to 16-bit loads occasionally corrupt a register. Hyperlands' fixed-point reverb and synth hit it,
  and the result was hiss heard only on the device. The fix was to move that DSP to float on the FPU: build with
  `-mcpu=r3 -mfprev1 -ffp-contract=off` (`FPU` in `tools/build.py`).
- **-O2 needs 64-bit divides.** At -O2 the compiler calls 64-bit divides that the chip's runtime lacks.
  `firmware/src/sk_rt.c` supplies them.
- **Run the sound from RAM.** `SK_HOT` and `OW_RF` in `firmware/src/core.h` place the sound path in `.ram_text` and
  `.ram_audio`. Calls back into the flash go through `SK_FAR`.
- **The two cores share the flash's code-fetch path.** With the second core on, code running from the flash on one
  core slows the other. In a busy song, moving the rest of the sound path into RAM recovered about 7 to 10 points of
  CPU with both cores running.
- **Hunt for idle work.** A bend left on used to process silence (about 3.5 points per track). The master now skips
  silent blocks, and OBERVAVE only recomputes its envelope when a knob moves. GLO › INFO's per-stage timers
  (`fx.c` prof) show where the time goes.
- **Check the balance of kits against synths.** Measure loudness, not peaks: `tests/zz_levels.c` records every kit
  and library sound at the default VOLUME for ffmpeg's `ebur128`. That's how the drums turned out to be 4 to 9 dB too
  hot.

## Tools

- **Sound library:** `tools/library.py` lists the 200 sounds in 14 banks, taken from the engines' factory programs.
  `tools/trim_banks.py` keeps only those programs, and `tools/level_library.py` balances them by measured level.
- **Pictures and video from the firmware:** `OW_SHOTS` in `tests/ow_test.c` saves screens, `tests/zz_clips.c` records
  world clips, and `tools/make_media.py` turns both into the site's images. `tests/zz_video.c` plays a whole
  performance through the firmware (audio, screen and timing), and `tools/make_video.py` turns it into the overview
  video.
- **Browser emulator:** Felucca's `web/emu`, built for Hyperlands with
  `EMU_CFLAGS="-DFM1SK_UI=1 -DFM1SK_SONG=1" sh web/emu/build.sh` (Emscripten).
  `web/emu/hl_emu_test.mjs` checks Hyperlands' gestures in it: loading a pattern, playing, saving, and saves kept
  across a reload.
- **Website:** `web/make_site.py` builds the installer, the emulator, the home page (`web/landing.html`) and the
  firmware package. `tools/site_bar.py` stamps the shared top menu into every page.

## Credits

Hyperlands is built on Felucca by Leo Kuroshita (Hügelton Instruments). Its synth engines come from Guru-600 (Marc
Massé), FM-106 (PatttF), M-vance (bk40-home), FMini-1 (ruppert), MONODRONE (monoeater) and OberVave (zvenson). The
browser emulator's design follows charlesvestal's X0X. Full credits: [README.md](README.md), [CREDITS.md](CREDITS.md)
and [THIRD_PARTY.md](THIRD_PARTY.md).
