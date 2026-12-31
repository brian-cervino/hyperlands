# Hyperlands: the code and sounds it takes from others

Hyperlands is built on **Felucca** by Leo Kuroshita (Hügelton Instruments), GPL-3.0. On top of it, it carries engines
from other FM-1 firmwares, each under its own license, with its copyright and license notices kept in its files.

| Engine in Hyperlands | From | Author | License | Files |
| --- | --- | --- | --- | --- |
| PROPHET (Prophet-600) | [Guru-600](https://github.com/MarcGoudy/guru-600) | Marc Massé | GPL-3.0 | `firmware/src/eng_p600.c`, `p600_bank.h` |
| JUNO (Juno-106 voice) | [FM-106](https://github.com/PatttF/fm-106) | PatttF | GPL-3.0 | `firmware/src/fm106/` (unchanged), `eng_juno.c` |
| SUPERSAW (JP-8000) | [M-vance / JT-80x0](https://github.com/bk40-home/M-vance) | bk40-home | GPL-3.0 | `firmware/src/eng_jp.c` (its laws, in floating point), `jp_bank.h` |
| FMINI (Moog-style mono) | [FMini-1](https://github.com/ruppert/fmini-1) | ruppert | GPL-3.0 | `firmware/src/eng_fmini.c`, `fmini/`, `fmini_bank.h` |
| MONO (drone engines) | [MONODRONE](https://github.com/monoeater/FM-1_Monodrone) | Michael (monoeater) | **MPL-2.0** | `firmware/src/monodrone/md_engines.h` (MPL-2.0: its source is this file), `eng_mono.c` (GPL-3.0) |
| OBERVAVE (Oberheim-style voice) | [OberVave](https://github.com/zvenson/obervave) | zvenson | GPL-3.0 | `firmware/src/eng_obv.c` (its oscillators as they are; its filters, saturation and filter envelope in floating point), `obv_lib.h` (`tools/gen_obv_lib.py`) |
| DRONE, ENSEMB (in the source, not built into the firmware) | [Caravel](https://github.com/bonszaimusic/caravel) | bonszaimusic | GPL-3.0 | `firmware/src/caravel/` (unchanged), `eng_caravel.c` |

The screen's vector drawing (the worlds) is from [h1](https://github.com/jakehandy/h1) by Jake Handy, MIT:
`firmware/src/ow_gfx.c`, changed for Hyperlands as its header says; licence text in `LICENSES/MIT-h1.txt`.

**MPL-2.0 inside a GPL-3.0 firmware.** MONODRONE's file (`monodrone/md_engines.h`) stays under the Mozilla Public
License 2.0 (its notice at its top, the license in `monodrone/LICENSE`); the firmware that includes it is a Larger
Work under MPL-2.0 section 3.3, distributed under GPL-3.0 (a Secondary License: the file carries no "Incompatible With
Secondary Licenses" notice). Its source, with the changes made to it (listed in its header), is published with this
firmware's.

The library's 200 sounds are programs from these engines' factory banks (changed: tools/trim_banks.py,
tools/library.py) and Hyperlands' own: FUZZ WALL and the others rebuilt from the prototype's recipes; MONO's 21 presets
(drones, choirs and harsh sounds, eng_mono.c); FM6's eight; OBERVAVE's twenty (tools/gen_obv_lib.py), reworked from
OberVave's factory programs.

## The SMK-37

| What | From | Author | License |
| --- | --- | --- | --- |
| The keyboard's hardware layer and its update loader, `firmware/bsp-smk37/` | [felucca-bsp](https://github.com/hugelton/felucca-bsp), branch `smk37-inhouse` | charlesvestal, keremimo and the authors in its `NOTICE` | MPL-2.0 |
| The screen's voltages and brightness curves, in `firmware/src/lcd.c` | [smk37_open](https://github.com/m-vave/smk37_open) | M-VAVE | GPL-3.0 |
| The order of the pads' lights, checked against it | [Felucca for the SMK-37](https://github.com/genkigenki/Felucca/tree/smk37) | makkuro (genkigenki) | GPL-3.0 |

makkuro's guide [fm1-to-smk37](https://github.com/genkigenki/fm1-to-smk37) (CC BY-NC 4.0) told us how the two keyboards differ. None of its text is here.
