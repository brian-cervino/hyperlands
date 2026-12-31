# Hyperlands for developers

Hyperlands is built on [Felucca](https://github.com/hugelton/Felucca) 1.8.3. The hardware layer, the voice and
effects framework, the installer and the browser emulator come from there. This page lists what Hyperlands adds
that other FM-1 firmwares can reuse, where it lives, and how it's tested.

**On this page:** [How to use a piece](#how-to-use-a-piece) · [Ready to reuse](#ready-to-reuse) ·
[Bigger systems to adapt](#bigger-systems-to-adapt) · [Browser tools](#browser-tools) ·
[What the hardware taught us](#what-the-hardware-taught-us) · [Tools](#tools) · [Credits](#credits)

Stuck, or found a mistake here? [Ask a question](https://github.com/brian-cervino/hyperlands/issues/new/choose).

Everything here is GPL-3.0-only, like the rest of Hyperlands. You can take any of it into your own project if your
project stays GPL-3.0 and keeps the credits. A few files carry other licences (MONODRONE's code is MPL-2.0;
Felucca-Engines is MIT); see [LICENSING.md](LICENSING.md) and [THIRD_PARTY.md](THIRD_PARTY.md).

Hyperlands' code builds in when the device build sets `FM1SK_UI=1` and `FM1SK_SONG=1` (`tools/build.py`). Felucca's own
host tests build with these off. To build and run the tests, see [BUILDING.md](BUILDING.md) and `tests/run_tests.sh`.

## How to use a piece

These steps assume your firmware is built on Felucca, as most of this code plugs into Felucca's tracks and parameters.

1. **Start from a release**, such as [the latest one](https://github.com/brian-cervino/hyperlands/releases/latest), not from work in progress.
2. **Read the comment at the top of the file.** It says what the code does, what it replaces and what it needs.
3. **Copy the file and include it in the same place.** The whole firmware compiles as one unit: `felucca.c` includes
   every other `.c` file, so the order matters. The table below shows where each piece goes.
4. **Bring its test.** Most run on a computer, without an FM-1.
5. **Keep the header and the credits**, and publish your source under GPL-3.0.

| Piece | Copy | Included by | What to connect |
| --- | --- | --- | --- |
| Circuit bends | `bend.c` | `felucca.c`, in the SLICER's place | `fx.c` calls `bend_block` once a block and `bend_track` for each track; the sequencer calls `slicer_start` on PLAY |
| Drum kits | `sk_voice.c`, `kv_voice.c` and their generated tables | `drum_voice.c` | `sk_strike` / `kv_strike` start a hit, `sk_run` / `kv_run` play it |
| Reverb | `ow_reverb.c`, `ow_reverb_cal.h` | `fx.c` | Set `FM1SK_REVERB`; it takes the place of Felucca's reverbs |
| Settings for each drum | `ow_dset.c` | `seq.c` | `ds_open` reads a step's drums, `ds_close` writes them back; the song format needs a place for them |
| Song kept after a crash | `rescue.c` | `project.c` | `rescue_keep` in the crash handler, `rescue_boot` at power-on (`main.c`); it uses our song record |
| Separate storage for each firmware | `owner.c` | `project.c` | Give your firmware its own `STYLE_MARK` and `STYLE_NAME` (`core.h`) |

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

Thirteen kits synthesized live, with no samples. As samples, the first ten alone would need 1 to 2 MB of flash.

- `firmware/src/sk_voice.c`: **SK-ONE**, matched by measurement to the Casio SK-1's drums. Its tables come from
  `tools/sk_ref.py` through `tools/gen_sk_tables.py`.
- `firmware/src/kv_voice.c`: **ANALOG 80, RHYTHM 78, ELECTRO 09, NEON 84, COLD MACHINE, GLITCH POP, MICRO CUTS,
  INDUSTRIAL, ACOUSTIC, BODY, ITALO and WITCH**. The tables come from `tools/kits_ref.py` through
  `tools/gen_kv_tables.py`.
- Every kit has six signature hits, and its own clave, rim and cowbell (`PERC` in `tools/kits_ref.py`).
- `firmware/src/eng_drum.c` plays them: the drum keyboard (one drum per key), and a per-kit output trim
  (`KV_TRIM_Q13`) that keeps every kit level with the synths.
- **Tests:** `tests/sk_test.c` with `tools/sk_compare.py`, including its `--kits` check of every drum against the
  reference.

### Effects and step settings for each drum

- **DRUM FX** (`ow_dfx`, `firmware/src/eng_drum.c`): each drum of a track can have its own chorus, delay and reverb
  sends, and its own amount of the track's effect.
- **Step settings** (`firmware/src/ow_dset.c`): each drum on a step can have its own accent, roll, chance and velocity.
  Steps whose drums don't differ take no extra memory. All the others share 1 KB, and identical settings are kept once.
- **Tests:** `tests/dset_test.c`, and `tests/drum2_test.c` for two drum tracks on two cores.

### Drives that keep the level

`ins_level`, `INS_OPEN` and `INS_MK` in `firmware/src/fx.c` keep a track's loudness and highs when Felucca's SOFT,
HARD, FOLD or FUZZ insert is on.

- **Tests:** `tests/drive_test.c` measures each drive's level and brightness.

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

### Safety for the player's music

- **After a crash** (`firmware/src/rescue.c`): the crash handler packs the song into memory that a restart doesn't
  clear, and the next start brings it back, stopped. It never writes to flash during a crash. We have tested it on a
  computer, not with a real crash on an FM-1.
- **Supply voltage** (the first lines of `fm1_main` in `firmware/src/main.c`): the boot loader leaves the chip at
  1.26 V and 1.40 V. M-VAVE's own firmware raises that to 1.38 V and 1.60 V, and so do we, before the second core
  starts. At the lower levels some FM-1s seem to misread memory when both cores are busy, which shows up as random
  crashes. If your firmware uses both cores, check this first. The levels stay until power-off, even into another
  firmware, so switch fully off between builds when you compare.
- **Crash details** (`crash_log` in `firmware/src/main.c`, `ow_crash_line` in `firmware/src/ow_ui.c`): the red screen's
  numbers, the build and the voltages, kept for GLO > INFO until power-off. A release build keeps its `.elf`
  (`tools/build.py --release`), which turns the PC and RETS numbers into a place in the code.
- **Black and white** (`firmware/src/ow_bw.h`): one flag turns every screen white on black. It works on the pixels just
  before they go to the panel (`cv_blit` in `gfx.c`, `lcd_fill` in `lcd.c`, `hw_present` in `ow_ui.c`), so pages need no
  second set of colours. Check anything only a colour tells apart: we gave muted tracks their own look.
- **Between firmwares** (`firmware/src/owner.c`): each firmware marks what it stores. Hyperlands never opens another
  firmware's songs with the wrong sounds, and asks before it clears them.
- **128 user presets** (`OW_UP`, `firmware/src/upreset.c`): kept in flash, with only a list of them in RAM.
- **Tests:** `tests/own_test.sh`, `web/test_own.mjs` and `tests/up128_test.c`.

### A voice budget

`VB_BUDGET`, `vb_cost` and `vb_fx` in `firmware/src/voice.c` limit notes by what they cost the processor rather than by
a fixed count. Each engine and kit has a cost, many of them measured on the FM-1. Heavy effects lower the budget. When
it's full, the oldest fading notes go first.

### MIDI clock out

`ow_rt` in `firmware/src/fx.c` sends clock over USB MIDI, with start and stop from `seq.c`, so the FM-1 can lead
other gear. The first pulse goes out with the first beat.

### Following a clock, and songs that change together

`midi_clock_tempo` in `firmware/src/midi_clock.c` works out the tempo over eight beats, so the number on screen stays
steady. `firmware/src/ow_link.c` (LINK) sends the song's number as a MIDI Song Select when a song loads, and the device
that follows loads the same slot and joins in on the beat. Songs are followed on the MIDI IN jack only.

- **Tests:** `tests/link_test.c` runs two of them on one clock.

### Two cores, shared by measured time

`mix_split` in `firmware/src/fx.c` picks which tracks the second core plays from the time each one took in the last
blocks (`part_tk`), instead of an estimate.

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

### The SMK-37

`BOARD=smk37` builds the same firmware for the SMK-37. `firmware/src/smk_*` is what that keyboard has and the FM-1 doesn't: its keys, pads, faders, wheels, pedal and MIDI OUT. `firmware/src/store_map.h` says where each keyboard keeps its songs, and `firmware/src/words.h` holds the names of the controls on the screen. The hardware layer is `firmware/bsp-smk37/`. The install page and the control map are `web/smk37.html` and `web/smk37_map.html`, made by `web/make_smk.py`. Tests: `tests/run_smk.sh` and `tests/run_smk_page.sh`.

## Browser tools

All of these run in Chrome or Edge from plain files, with no server and no libraries. `web/make_site.py` puts each page
together.

### Song files, setlists and MIDI

`web/hlsong.js` decodes and re-encodes song records, backs up and restores slots, reorders a setlist, and deletes a
slot. It also exports a song as a MIDI file (a track per part, drums on channel 10, the arrangement played through)
and imports a MIDI file onto a saved song's sounds. It works over Felucca's USB backup protocol, which Hyperlands
extends with a delete operation in `firmware/src/editor_backup.c`. `web/make_site.py` inlines it into the installer
page.

- **Tests:** `web/test_songs.mjs` checks it against the firmware's own code.

### The song sequencer

[Open it](https://brian-cervino.github.io/hyperlands/webapp/sequencer/). `web/sequencer/` is a whole song on one screen,
played by the firmware itself: `seq.c` and `build.sh` compile the firmware to WebAssembly, and `worklet.js` runs it as
the page's audio. The names, sounds and patterns come from the firmware, so a page built from your firmware shows yours.

- `web/hlseq.js` holds all the editing (notes, drums, bars, sections) with no page code in it, so you can put another
  interface on top.
- **Tests:** `web/test_seq.mjs` edits, plays and saves songs against the firmware's own code.

### The sound editor

[Open it](https://brian-cervino.github.io/hyperlands/webapp/editor/). `web/editor/index.html` shows every setting of a
sound and changes it on the FM-1 as you listen. Its controls are printed by the firmware's own code
(`web/editor/sim.c`) when the page is made, so they always match.

- `web/hllink.js` is the connection: it finds the FM-1, sends one request at a time, and reads, writes and backs up
  sounds. The messages are described in [web/EDITOR_PROTOCOL.md](web/EDITOR_PROTOCOL.md).
- **Tests:** `web/test_editor.mjs` runs it against a simulated FM-1.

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
worlds draw with code from Jake Handy's [h1](https://github.com/jakehandy/h1) (MIT, `firmware/src/ow_gfx.c`). The
browser emulator's design follows charlesvestal's X0X. Full credits: [README.md](README.md), [CREDITS.md](CREDITS.md)
and [THIRD_PARTY.md](THIRD_PARTY.md).
