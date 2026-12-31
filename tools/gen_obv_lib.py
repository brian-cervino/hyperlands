#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Dec 7): OBERVAVE's programs (styles/<STYLE>/sounds/obv_lib.h) for eng_obv.c.

OberVave (zvenson/obervave, GPL-3.0) keeps a patch as one byte per parameter (its obv_params.h PDEF, the defaults
below) and its factory programs as the values that differ from them (obv_patches.h). Hyperlands' programs are written
the same way: each starts from one of OberVave's factory programs (named in the comment) and is reworked for the Sound
Brief (darker filters, slower brass, more drift, our sends). What the host does for the engine comes out of the patch
here: the amplitude envelope (P_ATK..P_REL, the host's law), the LFO (its rate, wave, fade and depths), MONO / UNISON,
GLIDE and SPREAD; the rest stays in the patch the engine reads (OBV_PATCH, by E7)."""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import style  # noqa: E402

NAMES = ["O1_WAVE", "O1_PW", "O1_LVL", "NOISE", "O2_WAVE", "O2_PW", "O2_LVL", "O2_SEMI", "SYNC", "XMOD", "ENV_O2",
         "O2_FINE", "CUTOFF", "RESO", "FENV_AMT", "KEYTRK", "FTYPE", "DRIVE", "VEL_FLT", "VEL_AMP", "FA", "FD", "FS",
         "FR", "AA", "AD", "AS", "AR", "LFO_SHAPE", "LFO_RATE", "LFO_DELAY", "LFO_PHASE", "LFO_PITCH", "LFO_PWM",
         "LFO_FLT", "LFO_AMP", "LFO_PITCH_TO", "LFO_PWM_TO", "MODE", "UNI_N", "UNI_DET", "GLIDE", "VINTAGE", "SPREAD",
         "BEND", "VOLUME", "MOD_DEPTH", "ARP_MODE", "ARP_DIV", "ARP_OCT", "ARP_GATE", "FMORPH"]
P = {n: i for i, n in enumerate(NAMES)}
DEF = dict(O1_WAVE=1, O1_PW=64, O1_LVL=110, NOISE=0, O2_WAVE=1, O2_PW=64, O2_LVL=100, O2_SEMI=24, SYNC=0, XMOD=0,
           ENV_O2=64, O2_FINE=70, CUTOFF=80, RESO=20, FENV_AMT=90, KEYTRK=64, FTYPE=4, DRIVE=0, VEL_FLT=40,
           VEL_AMP=60, FA=20, FD=70, FS=40, FR=60, AA=10, AD=70, AS=100, AR=60, LFO_SHAPE=0, LFO_RATE=70,
           LFO_DELAY=0, LFO_PHASE=1, LFO_PITCH=0, LFO_PWM=0, LFO_FLT=0, LFO_AMP=0, LFO_PITCH_TO=2, LFO_PWM_TO=2,
           MODE=0, UNI_N=4, UNI_DET=30, GLIDE=0, VINTAGE=30, SPREAD=60, BEND=2, VOLUME=100, MOD_DEPTH=0,
           ARP_MODE=0, ARP_DIV=3, ARP_OCT=1, ARP_GATE=64, FMORPH=0)
W_OFF, W_SAW, W_PLS, W_BOTH = 0, 1, 2, 3
LP12, HP12, BP12, NOTCH, LP24, SEM = range(6)
POLY, DUAL, UNISON, MONO = range(4)
L_TRI, L_SAW, L_RAMP, L_SQR, L_SH, L_RND = range(6)

# (name, category's suggested pattern, {OberVave values}, host sends FX(DIST, CHORUS, DELAY, REVERB))
PROGRAMS = [
    # basses
    ("OB BASS", 2, dict(MODE=MONO, O2_WAVE=W_PLS, O2_PW=50, O2_SEMI=12, O2_FINE=66, CUTOFF=38, RESO=28, FENV_AMT=108,
                        FD=58, FS=12, AA=1, AD=70, AS=110, AR=28, DRIVE=45, GLIDE=8, VINTAGE=45, KEYTRK=70),
     (25, 0, 0, 6)),                                      # FAT BASS, darker and driven: a round analog bass
    # (Dec 17) SQUELCH cut: its place is RUST, for HARSH
    ("RUST", 2, dict(O2_FINE=82, XMOD=45, DRIVE=127, CUTOFF=96, RESO=34, FTYPE=LP12, FENV_AMT=84, FD=64, FS=84, AA=22,
                     AR=40, VINTAGE=85, KEYTRK=80, SPREAD=90),
     (70, 0, 15, 18)),                                    # a broken-speaker saw wall
    ("XMOD GROWL", 2, dict(MODE=MONO, XMOD=96, O2_SEMI=19, CUTOFF=70, RESO=44, FENV_AMT=104, FD=66, FS=52, DRIVE=96,
                           AA=8, AR=35, VINTAGE=50, KEYTRK=80, LFO_FLT=34, LFO_RATE=52),   # (Dec 17: brighter, a slow
                                                                                        # growl on the filter)
     (40, 0, 0, 6)),                                      # XMOD GROWL: EBM / industrial grind
    # leads
    ("SYNC SWEEP", 4, dict(MODE=MONO, O1_LVL=0, O2_LVL=120, SYNC=1, ENV_O2=100, O2_SEMI=31, FA=0, FD=82, FS=25, CUTOFF=86,
                           RESO=12, GLIDE=18, AA=2, AR=40, FENV_AMT=82, LFO_PITCH=12, LFO_DELAY=70, LFO_RATE=72,
                           DRIVE=20, VINTAGE=45),
     (10, 20, 35, 22)),                                   # SYNC LEAD: the classic swept sync, buzzing
    ("OB SOLO", 4, dict(MODE=MONO, O1_WAVE=W_PLS, O1_PW=40, O2_WAVE=W_PLS, O2_PW=64, O2_SEMI=12, O2_FINE=66, O2_LVL=80,
                        CUTOFF=58, RESO=10, FENV_AMT=84, FD=80, FS=70, GLIDE=46, AA=14, AR=50, LFO_PWM=40, LFO_RATE=40,
                        LFO_PITCH=12, LFO_DELAY=90, DRIVE=20, VINTAGE=60),   # (Dec 17: pulses an octave apart, round)
     (10, 15, 35, 25)),                                   # SOLO LEAD: a raw analog lead, a little darker
    ("OB UNISON", 4, dict(MODE=UNISON, UNI_N=4, UNI_DET=55, O2_FINE=67, CUTOFF=80, RESO=15, FA=10, AA=5, GLIDE=22,
                          LFO_PITCH=10, LFO_DELAY=70, SPREAD=110, AR=55, VINTAGE=55),
     (0, 25, 35, 35)),                                    # UNISON LD: a soaring stack
    ("OB SCREAM", 4, dict(MODE=UNISON, UNI_N=4, UNI_DET=40, O1_LVL=50, O2_LVL=120, SYNC=1, O2_SEMI=36, ENV_O2=108,
                          XMOD=30, CUTOFF=84, RESO=104, FENV_AMT=104, FD=84, FS=70, DRIVE=124, GLIDE=18, AA=8, AR=40,
                          LFO_PITCH=12, LFO_DELAY=70, VINTAGE=50),   # (Dec 17: sync swept up, the filter singing, clipped)
     (30, 0, 30, 20)),                                    # SCREAM LD: a shriek
    # pads
    ("OB STRINGS", 8, dict(O1_WAVE=W_PLS, O2_WAVE=W_PLS, O2_PW=40, O2_FINE=73, LFO_PWM=60, LFO_RATE=48, AA=62, AR=92,
                           FA=50, CUTOFF=66, FENV_AMT=74, RESO=6, SPREAD=110, VINTAGE=60),
     (0, 70, 15, 55)),                                    # PWM STRINGS: washed strings
    ("HOLLOW PAD", 8, dict(O1_WAVE=W_PLS, O1_PW=20, O2_WAVE=W_PLS, O2_PW=108, O2_FINE=76, FTYPE=NOTCH, CUTOFF=62,
                           LFO_PWM=40, LFO_RATE=38, AA=75, AR=100, FENV_AMT=64, SPREAD=110, VINTAGE=55),
     (0, 55, 20, 60)),                                    # HOLLOW PAD: cold and dark
    ("DARK SWEEP", 8, dict(O2_SEMI=12, O2_FINE=73, CUTOFF=26, RESO=42, FENV_AMT=118, FA=112, FD=112, FS=45, FR=108,
                           AA=90, AR=110, LFO_FLT=14, LFO_RATE=22, VINTAGE=75, SPREAD=120),
     (0, 35, 25, 70)),                                    # SWEEP PAD / DARK PAD: the slow filter opening
    ("NEON PAD", 8, dict(O1_WAVE=W_PLS, O1_PW=50, O2_WAVE=W_BOTH, O2_PW=80, O2_FINE=74, LFO_PWM=45, LFO_RATE=42,
                         CUTOFF=50, RESO=12, FENV_AMT=80, FA=90, FD=100, FS=50, FR=100, AA=82, AR=108, VINTAGE=60,
                         SPREAD=120),
     (0, 65, 25, 65)),                                    # NEON PAD: a glow
    # stabs
    ("OB BRASS", 0, dict(O2_FINE=72, CUTOFF=50, RESO=22, FENV_AMT=110, FA=28, FD=74, FS=32, FR=50, AA=12, AD=60, AS=96,
                         AR=45, DRIVE=28, VINTAGE=55, SPREAD=90),
     (10, 25, 20, 30)),                                   # BRASS STAB, darker: the big poly brass hit
    ("SYNC BRASS", 0, dict(SYNC=1, O1_LVL=60, O2_LVL=115, O2_SEMI=29, ENV_O2=96, CUTOFF=56, RESO=20, FENV_AMT=100, FA=14,
                           FD=64, FS=46, AA=18, AR=46, DRIVE=48, VINTAGE=55, SPREAD=100, O2_FINE=70),   # (Dec 17 r3: it was high
                                                                       # and tinny: the sync a fourth lower, OSC 1 back for body)
     (10, 20, 25, 28)),                                   # SYNC BRASS: the brass with a sync bite
    ("MIDNIGHT STAB", 0, dict(O2_SEMI=31, O2_LVL=80, CUTOFF=54, RESO=22, FENV_AMT=98, FA=34, FD=50, FS=18, AA=38, AD=55,
                              AS=30, AR=42, DRIVE=25, SPREAD=100, VINTAGE=45),
     (0, 20, 45, 35)),                                    # STAB CHORD with a fifth: a delay-heavy stab
    # plucks
    ("OB PLUCK", 13, dict(O2_FINE=67, O2_LVL=80, FTYPE=LP24, RESO=18, CUTOFF=48, FENV_AMT=90, FD=60, FS=0, FA=30,
                          AD=66, AS=0, AR=36, KEYTRK=80, AA=38, VINTAGE=40),   # (Dec 17: it clicked; rebuilt
                                                                               # round: saws, 24 dB, a few ms to open)
     (0, 15, 45, 28)),                                    # CLAV PLUCK: a driving arp
    # choir
    ("AIR CHOIR", 5, dict(O1_WAVE=W_PLS, O1_PW=30, O2_WAVE=W_PLS, O2_PW=95, O2_FINE=75, FTYPE=SEM, FMORPH=40, CUTOFF=62,
                          RESO=32, LFO_PWM=55, LFO_RATE=30, NOISE=14, AA=92, AR=106, FENV_AMT=64, SPREAD=120, VINTAGE=55),
     (0, 75, 15, 70)),                                    # AIR CHOIR: an airy "oh"
    # drone
    ("SPACE DRONE", 5, dict(O2_FINE=80, O2_SEMI=31, O2_LVL=70, CUTOFF=58, RESO=40, VOLUME=127, LFO_SHAPE=L_SH,
                            LFO_FLT=30, LFO_RATE=28, FENV_AMT=64, AA=95, AR=118, VINTAGE=90, SPREAD=127),
     (0, 30, 40, 75)),                                    # SPACEDRONE: a bed to play over
    # (Dec 17: properly harsh sounds, industrial)
    # (Dec 17, round 3: SHRAPNEL cut: its place is SKIN SHRIEK, the same tear kept in key)
    ("SKIN SHRIEK", 0, dict(O2_SEMI=36, SYNC=1, ENV_O2=90, O2_LVL=115, O1_LVL=40, XMOD=30, NOISE=15, FTYPE=BP12,
                            CUTOFF=78, RESO=90, FENV_AMT=96, FD=72, FS=55, DRIVE=110, AA=18, AR=45, VINTAGE=60, SPREAD=90),
     (60, 0, 25, 30)),                                    # a metallic shriek, two octaves of sync, a band ringing
    ("SCRAPE", 13, dict(O1_LVL=60, O2_LVL=0, NOISE=110, FTYPE=BP12, CUTOFF=70, RESO=110, FENV_AMT=110, FD=80, FS=50,
                        LFO_SHAPE=L_SH, LFO_RATE=100, LFO_FLT=70, DRIVE=100, AA=15, AR=50, VINTAGE=60, SPREAD=110),
     (60, 0, 25, 30)),                                    # noise through a ringing band, stepped: metal dragged on metal
    ("MACHINE", 0, dict(O1_WAVE=W_PLS, O1_PW=20, O2_SEMI=35, XMOD=100, FTYPE=NOTCH, CUTOFF=74, DRIVE=96, FENV_AMT=108,
                        FD=50, FS=20, AA=14, AD=60, AS=40, AR=40, VINTAGE=60),
     (50, 0, 30, 30)),                                    # a clanging, out-of-tune hit: a factory floor stab
]

FS = 44100


def ob_ms(v):            # OberVave's envelope time: 0.5 ms .. 10 s
    return 0.5 * 20000 ** (v / 127)


def host_t(ms):          # the host's: ms = 10000 ** (v / 127)
    return max(0, min(127, round(127 * math.log10(max(ms, 1.0)) / 4)))


def host_lfo(v):         # OberVave 0.05 * 600 ** (v / 127) Hz -> the host's 0.05 * 800 ** (v / 127)
    hz = 0.05 * 600 ** (v / 127)
    return max(0, min(127, round(127 * math.log(hz / 0.05) / math.log(800))))


def build(prog):
    name, pat, over, fx = prog
    v = dict(DEF)
    v.update(over)
    patch = [v[n] for n in NAMES]
    # the host's amplitude envelope (attack: reaches 1.0 at OberVave's time; decay, release: 95 % at its time, the
    # host's 99 %: x 4.6 / 3)
    env = [host_t(ob_ms(v["AA"])), host_t(ob_ms(v["AD"]) * 4.6 / 3), v["AS"], host_t(ob_ms(v["AR"]) * 4.6 / 3)]
    # the host's LFO: rate, wave (SIN TRI SAW SQR S&H), fade, depths
    lw = {L_TRI: 1, L_SAW: 2, L_RAMP: 2, L_SQR: 3, L_SH: 4, L_RND: 4}[v["LFO_SHAPE"]]
    delay = 5000 * (v["LFO_DELAY"] / 127) ** 2
    lfade = host_t(1.5 * delay) if v["LFO_DELAY"] else 0
    d = v["LFO_PITCH"]
    pit = max(0, min(63, round(((d * d) >> 7) * 24 / 256 / 12 * 64)))   # semis -> the host's +-64 = +-12 semis
    d = v["LFO_FLT"]
    flt = max(0, min(63, round(((d * d) >> 7) * 97 / 256 / 0.856 / 2)))   # semis -> host cutoff units (lfo * x >> 7)
    d = v["LFO_PWM"]
    pwfrac = 32767 * ((d * d) >> 7) * 256 / 2 ** 32
    shp = max(0, min(63, round(pwfrac / 0.25 * 64)))
    lamp = v["LFO_AMP"]
    voice = {POLY: 0, DUAL: 0, UNISON: 3, MONO: 2}[v["MODE"]]   # V_POLY, V_LEGATO, V_UNISON
    det = round(v["UNI_DET"] * 0.6) if v["MODE"] == UNISON else 40
    gl = host_t(5.0 * 1000 ** (v["GLIDE"] / 127)) if v["GLIDE"] else 0
    sprd = v["SPREAD"]
    e = [v["CUTOFF"], v["RESO"], v["FENV_AMT"] - 64, v["FTYPE"], v["O2_SEMI"] - 24, v["O2_FINE"] - 64, v["DRIVE"]]
    x = [v["FA"], v["FD"], v["FS"], v["FR"], host_lfo(v["LFO_RATE"]), lw, lfade, pit, flt, shp, lamp, voice, det, gl, sprd]
    return name, pat, e, env, voice == 2, fx, patch, x


def programs():
    """the programs of the style being built: its own (OBV_PROGRAMS in its library.py, the same shape), else Hyperlands'"""
    return getattr(style.load("library"), "OBV_PROGRAMS", None) or PROGRAMS


def main(out):
    L = ["/* SPDX-License-Identifier: GPL-3.0-only",
         " * Generated by tools/gen_obv_lib.py (do not edit): OBERVAVE's programs, Hyperlands' own on OberVave's factory",
         " * programs (zvenson/obervave, obv_patches.h). OBV_PATCH: the patch (OberVave's PDEF order, P_O1_WAVE .. P_FMORPH);",
         " * OBV_X: what the host plays for it (F-ENV A D S R; LFO RATE WAVE FADE PIT FLT SHP AMP; VOICE DETUNE GLIDE SPREAD). */",
         "", "static const preset_t OBV_PRESETS[] = {"]
    rows = [build(p) for p in programs()]
    for i, (name, pat, e, env, mono, fx, patch, x) in enumerate(rows):
        pt = f", PAT({pat})" if pat else ""
        L.append(f'    {{"{name}", {{{", ".join(map(str, e + [i]))}}}, {{{", ".join(map(str, env))}}}, 0, {int(mono)}, '
                 f"FX({fx[0]}, {fx[1]}, {fx[2]}, {fx[3]}){pt}}},")
    L.append("};")
    L.append(f"#define OBV_NLIB {len(rows)}u")
    L.append(f"#define OBV_NP {len(NAMES)}u")
    L.append("static const uint8_t OBV_PATCH[OBV_NLIB][OBV_NP] = {")
    for r in rows:
        L.append("    {" + ", ".join(map(str, r[6])) + "},   /* " + r[0] + " */")
    L.append("};")
    L.append("static const uint8_t OBV_X[OBV_NLIB][15] = {")
    for r in rows:
        L.append("    {" + ", ".join(map(str, r[7])) + "},")
    L.append("};")
    Path(out).write_text("\n".join(L) + "\n")
    print(f"{out}: {len(rows)} programs")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else str(style.own("sounds", "obv_lib.h")))
