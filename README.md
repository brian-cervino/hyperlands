# Hyperlands

Industrial, EBM and synthpop firmware for the M-VAVE FM-1.

Hyperlands turns the FM-1 into a four-track synth and sequencer for rivetheads, goths and post-punks. Start from a pattern built for your genre, write parts on the keys, arrange them into songs, and play a whole set live.

## What you get

- **Sounds designed for your world.** 200 sounds and 10 drum kits made for industrial, EBM, darkwave and synthpop, on engines modelled on classic analog polysynths, supersaw and FM synths, with extra engines for drones, noise and choirs.
- **Get ideas out fast.** 10 genre-inspired patterns, each with its kit and a matching bass, pad and lead, or a blank sequence. Write notes step by step or record them live.
- **From sequences to songs to sets.** Sequences up to 64 bars, named sections, arrangements with repeats, fills and drop-outs, and songs that play straight into the next one for a live set.
- **Four tracks** in any mix of synths and drum kits. Each track has its own drive, mod or pulse effect and its own sends to the shared chorus, delay and reverb. Synth tracks add an arpeggiator and chord mode.
- **15 circuit bend algorithms**, one per track, from stutters and reversed slices to bit rot.
- **PERFORM mode** for mutes, solos, filter sweeps, section jumps, loops and fills while the music plays.
- **Worlds**: animated visuals on the home screen that react to every track.

## Install

1. Connect the FM-1 to your computer by USB (a data cable, straight into the computer).
2. Open the [Hyperlands installer](https://brian-cervino.github.io/hyperlands/webapp/installer/) in Chrome or Edge.
3. Press **Install** and leave the FM-1 connected until it finishes.

The installer page also backs up your songs, puts your setlist in order, and exports or imports songs as MIDI.

**Going back.** **Return to official firmware** on the installer page saves a backup of your music, then installs M-VAVE's own firmware from the file you download from M-VAVE (V15 or V16).

Hyperlands is based on Felucca 1.8.3, which supports the newer FM-1 units with UC25HQ80 flash. If an install ever fails and the FM-1 won't start, recovery needs an [FM-1 Transporter](https://github.com/kurogedelic/FM-1-transporter).

## Learn it

- **The [Field Guide](https://brian-cervino.github.io/hyperlands/guide/)** covers everything, from a three-step quick start to every page and control.
- **On the FM-1**, tap GLO: its first page, GUIDE, shows the controls for the screen you came from.

## Build from source

The firmware builds in Docker with the JieLi toolchain and three files from the JieLi AC79 SDK. See [BUILDING.md](BUILDING.md).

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

Many of the library's sounds start from these projects' factory programs. Details: [THIRD_PARTY_OFFWORLD.md](THIRD_PARTY_OFFWORLD.md), [CREDITS.md](CREDITS.md) and [LICENSING.md](LICENSING.md).

Hyperlands was developed with the help of an AI coding assistant (code, tests and documentation). Its design, sounds and direction are the maintainer's.

## Support

Hyperlands is a community release with no warranty: you install it at your own risk. Please report problems in the [issue tracker](../../issues).

M-VAVE and FM-1 are trademarks of their respective owners. Hyperlands is not affiliated with, endorsed by or supported by M-VAVE.
