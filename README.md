<p align="center">
  <a href="https://brian-cervino.github.io/hyperlands/"><img src="docs/hyperlands/banner.webp" alt="Hyperlands: firmware for the M-VAVE FM-1" width="100%"></a>
</p>

<h3 align="center">
  <a href="https://brian-cervino.github.io/hyperlands/webapp/installer/">Install on your FM-1</a> ·
  <a href="https://brian-cervino.github.io/hyperlands/webapp/emu/">Emulator</a> ·
  <a href="https://brian-cervino.github.io/hyperlands/guide/">Manual</a> ·
  <a href="RELEASE_NOTES.md">What's new</a> ·
  <a href="https://brian-cervino.github.io/hyperlands/">Website</a>
</h3>

<p align="center">Free, open source (GPL-3.0) · Installs from Chrome or Edge over USB · Go back to the official firmware any time</p>

# Hyperlands

Industrial, EBM and synthpop firmware for the M-VAVE FM-1.

**This branch is Hyperlands for the M-VAVE SMK-37 Pro and Elite.** [Install it here](https://brian-cervino.github.io/hyperlands/smk37/). To build it, see [BUILDING.md](BUILDING.md#build-it-for-an-smk-37). The FM-1's version is on the [`main` branch](https://github.com/brian-cervino/hyperlands), and the rest of this page is about that one.

Hyperlands turns the FM-1 into a four-track synth and sequencer for rivetheads, goths and post-punks. Start from a pattern built for your genre, write parts on the keys, arrange them into songs, and play a whole set live.

## How it works

These are the FM-1's real screens, captured from the firmware.

<table>
<tr>
<td width="33%" valign="top"><img src="docs/hyperlands/screen-pattern.png" alt="SEQ SETTINGS with the GATED80S pattern" width="100%"><br><b>1 · Start from a pattern.</b> Long-press SEQ and pick one of 10 genre-inspired patterns: the drums and their kit, a matching bass, pad and lead, the tempo and a world.</td>
<td width="33%" valign="top"><img src="docs/hyperlands/screen-sound.png" alt="Browsing the BASS: DRIVE bank" width="100%"><br><b>2 · Find the sound.</b> Turn PRESETS through 200 sounds in 14 banks, and turn ALGORITHM to add one of 15 circuit bends.</td>
<td width="33%" valign="top"><img src="docs/hyperlands/screen-notes.png" alt="The piano roll" width="100%"><br><b>3 · Write the notes.</b> A piano roll for every synth track, with chords, ties, slides, accents, ratchets and chance.</td>
</tr>
<tr>
<td valign="top"><img src="docs/hyperlands/screen-drums.png" alt="The drum grid" width="100%"><br><b>4 · Program the drums.</b> A 16-step grid, and every key of a drum track plays its own drum.</td>
<td valign="top"><img src="docs/hyperlands/screen-arrange.png" alt="ARRANGE: sections in rows with repeats" width="100%"><br><b>5 · Arrange a song.</b> Up to eight sections in a sequence of up to 64 bars, arranged in up to 32 rows.</td>
<td valign="top"><img src="docs/hyperlands/screen-perform.png" alt="PERFORM: mutes, sweeps and section jumps" width="100%"><br><b>6 · Play it live.</b> Long-press HOME for mutes, solos, filter sweeps, section jumps and fills.</td>
</tr>
</table>

### Worlds

The home screen is a world that moves with every track. Each song picks one of five, or a plain track view.

<p align="center">
  <img src="docs/hyperlands/world-ether.webp" alt="ETHER" width="19%">
  <img src="docs/hyperlands/world-pulsar.webp" alt="PULSAR" width="19%">
  <img src="docs/hyperlands/world-chroma.webp" alt="CHROMA" width="19%">
  <img src="docs/hyperlands/world-iris.webp" alt="IRIS" width="19%">
  <img src="docs/hyperlands/world-halo.webp" alt="HALO" width="19%">
</p>

## What you get

- **Sounds designed for your world.** 200 sounds and 13 drum kits made for industrial, EBM, darkwave and synthpop, on engines modelled on classic analog polysynths, supersaw and FM synths, with extra engines for drones, noise and choirs.
- **Get ideas out fast.** 10 genre-inspired patterns, each with its kit and a matching bass, pad and lead, or a blank sequence. Write notes step by step or record them live.
- **From sequences to songs to sets.** Sequences up to 64 bars, named sections, arrangements with repeats, fills and drop-outs, and songs that play straight into the next one for a live set.
- **Four tracks** in any mix of synths and drum kits. Each track has its own drive, mod or pulse effect and its own sends to the shared chorus, delay and reverb. On a drum track, every drum can have its own amounts. Synth tracks add an arpeggiator and chord mode.
- **15 circuit bend algorithms**, one per track, from stutters and reversed slices to bit rot.
- **PERFORM mode** for mutes, solos, filter sweeps, section jumps, loops and fills while the music plays.

## Install

1. Connect the FM-1 to your computer by USB (a data cable, straight into the computer).
2. Open the [Hyperlands installer](https://brian-cervino.github.io/hyperlands/webapp/installer/) in Chrome or Edge.
3. Press **Install** and leave the FM-1 connected until it finishes.

The same page backs up your songs and sounds.

**Writing songs on your computer.** The [Hyperlands sequencer](https://brian-cervino.github.io/hyperlands/webapp/sequencer/) lays out a whole song on a big screen and plays it with the firmware's own sounds, with or without an FM-1 connected. Save the song to your FM-1, a song file or MIDI.

**Editing on your computer.** The [Hyperlands editor](https://brian-cervino.github.io/hyperlands/webapp/editor/) shows every setting of a sound at once and changes it on the FM-1 as you listen. It also keeps your 128 sounds and your setlist in order, and exports or imports songs as MIDI.

**Coming from another firmware.** Hyperlands opens only its own songs and sounds, and may write over another firmware's when you save. If you want to keep those, back them up with that firmware's own installer first. The Hyperlands installer reminds you before it installs.

**Going back.** **Go back to the official firmware** on the installer page saves a backup of your music, then installs M-VAVE's own firmware from the file you download from M-VAVE (V15 or V16).

Hyperlands is based on Felucca 1.8.3, which supports the newer FM-1 units with UC25HQ80 flash. If an install ever fails and the FM-1 won't start, recovery needs an [FM-1 Transporter](https://github.com/kurogedelic/FM-1-transporter).

## Learn it

- **The [Field Guide](https://brian-cervino.github.io/hyperlands/guide/)** covers everything, from a three-step quick start to every page and control.
- **On the FM-1**, tap GLO: its first page, GUIDE, shows the controls for the screen you came from.

## Build from source

The firmware builds in Docker with the JieLi toolchain and three files from the JieLi AC79 SDK. See [BUILDING.md](BUILDING.md).

## For developers

The circuit bends, drum kits, low-noise reverb, song mode, crash recovery, browser sequencer and sound editor can all be reused in other FM-1 firmwares. [DEVELOPERS.md](DEVELOPERS.md) explains each one, where it lives, how to add it to your own firmware and how it's tested, plus what we learned about the FM-1's hardware.

## Credits and licence

Hyperlands is free software under [GPL-3.0-only](LICENSE). It is built on [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments), including its drum engine, effects, FM6 engine (msfa from Dexed, Apache-2.0) and hardware layer.

Its synth engines come from other FM-1 firmwares, each under its own licence:

| Engine | From | Author |
| --- | --- | --- |
| PROPHET | [Guru-600](https://github.com/MarcGoudy/guru-600) | Marc Massé |
| JUNO | [FM-106](https://github.com/PatttF/fm-106) | PatttF |
| SUPERSAW | [M-vance](https://github.com/bk40-home/M-vance) | bk40-home |
| FMINI | [FMini-1](https://github.com/ruppert/fmini-1) | ruppert |
| MONO | [MONODRONE](https://github.com/monoeater/FM-1_Monodrone) | monoeater (MPL-2.0) |
| OBERVAVE | [OberVave](https://github.com/zvenson/obervave) | zvenson |

Many of the library's sounds start from these projects' factory programs. The home screen's worlds draw with code from [h1](https://github.com/jakehandy/h1) by Jake Handy (MIT). Details: [THIRD_PARTY.md](THIRD_PARTY.md), [CREDITS.md](CREDITS.md) and [LICENSING.md](LICENSING.md).

Hyperlands was developed with the help of an AI coding assistant (code, tests and documentation). Its design, sounds and direction are the maintainer's.

## Support

Hyperlands is a community release with no warranty: you install it at your own risk.

- **Something wrong?** [Report a bug](https://github.com/brian-cervino/hyperlands/issues/new?template=bug_report.yml).
- **Want something added?** [Share an idea](https://github.com/brian-cervino/hyperlands/issues/new?template=idea.yml).
- **Not sure how it works?** The [Field Guide](https://brian-cervino.github.io/hyperlands/guide/) covers every page, or [ask a question](https://github.com/brian-cervino/hyperlands/issues/new?template=question.yml).

See what's [already reported or suggested](https://github.com/brian-cervino/hyperlands/issues), and [CONTRIBUTING.md](CONTRIBUTING.md) if you'd like to help with the code.

M-VAVE and FM-1 are trademarks of their respective owners. Hyperlands is not affiliated with, endorsed by or supported by M-VAVE.
