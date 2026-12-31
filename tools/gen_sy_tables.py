#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK (Off World): the prototype's analog voice (avVoice / class AVoice) as tables for
firmware/src/sy_voice.c: each sound's settings worked out the way avVoice builds its processor options (P), with
the coefficients worked out here as the page does (levels, the unison's pans), and the shared tables (the ladder's cutoff
gain over pitch, 2^x; the reverb uses them too). The C voice runs in float on the FM-1's FPU (Nov 30).

Phase 5 first step (Nov 29): two sounds, the heaviest of the bank, for the CPU test on the FM-1: SUPERSAW PAD
(7-voice saw stack) and ANTHEM SAW (7-voice stack, tempo gate). The rest of the bank follows from the prototype's
own data (a dump of PATCHES), batch by batch.

  tools/gen_sy_tables.py OUT.h
"""
import json
import math
import struct
import sys
from pathlib import Path

SR = 44100
SR2 = SR * 2
CT = 8                                   # control rate: every 8 samples (sy_voice.c SY_CT)
AVW = {"saw": 0, "pulse": 1, "tri": 2, "sine": 3}

# the prototype's sound bank (its PATCHES as the page builds them: defaults, level trims), exported from the page:
# tools/sy_bank.json. The analog voice's sounds (av) built here, in this order (the engine's presets)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import style  # noqa: E402
BANK = json.load(open(style.path("sy_bank.json")))   # (the style's: styles/<STYLE>/)
# every analog-voice sound of the bank (Nov 30): SUPERSAW PAD and ANTHEM SAW first (the first install's, so a saved
# SND 0 / 1 stays the same sound), then the bank's order
FIRST = ["SUPERSAW PAD", "ANTHEM SAW"]
SOUNDS = [next(p for p in BANK if p["name"] == n) for n in FIRST] + \
         [p for p in BANK if p.get("av") and p["name"] not in FIRST]
# the prototype's categories as Felucca's PRESETS letters (category.c: B L P U K D F O) and the pattern each suggests
# (engines.c PATTERNS: 4 LEAD, 5 PAD, 6 KEYS, 13 ARP)
# the general voice (voice(): gv_voice.c): every sound that is neither the analog voice nor (batch 3:
# later) a drone or a sung voice, in the bank's order. Batch 1 (Nov 30): oscillator lists, filters; batch 2: FM, struck
# partials, plucked strings, resonators, impulses, bloom, ring modulation
GV_SOUNDS = [p for p in BANK if not p.get("av") and not p.get("drone") and not p.get("fmt") and not p.get("vox")]
# batch 3 (Dec 1): the sung voices (formants) and the drones (their slow evolution), after the others (a saved sound
# keeps its number)
GV_SOUNDS += [p for p in BANK if not p.get("av") and (p.get("drone") or p.get("fmt") or p.get("vox"))]
# the prototype's vowels: FMT5 (VOICE v2, per voice type: 5 formants [Hz, dB, bandwidth]) and VOW
# (the first VOICE: 3 formants [Hz, gain, bandwidth])
FMT5 = {"sop": {"a": [[800, 0, 80], [1150, -6, 90], [2900, -32, 120], [3900, -20, 130], [4950, -50, 140]], "e": [[350, 0, 60], [2000, -20, 100], [2800, -15, 120], [3600, -40, 150], [4950, -56, 200]], "i": [[270, 0, 60], [2140, -12, 90], [2950, -26, 100], [3900, -26, 120], [4950, -44, 120]], "o": [[450, 0, 70], [800, -11, 80], [2830, -22, 100], [3800, -22, 130], [4950, -50, 135]], "u": [[325, 0, 50], [700, -16, 60], [2700, -35, 170], [3800, -40, 180], [4950, -60, 200]]}, "alto": {"a": [[800, 0, 80], [1150, -4, 90], [2800, -20, 120], [3500, -36, 130], [4950, -60, 140]], "e": [[400, 0, 60], [1600, -24, 80], [2700, -30, 120], [3300, -35, 150], [4950, -60, 200]], "i": [[350, 0, 50], [1700, -20, 100], [2700, -30, 120], [3700, -36, 150], [4950, -60, 200]], "o": [[450, 0, 70], [800, -9, 80], [2830, -16, 100], [3500, -28, 130], [4950, -55, 135]], "u": [[325, 0, 50], [700, -12, 60], [2530, -30, 170], [3500, -40, 180], [4950, -64, 200]]}, "tenor": {"a": [[650, 0, 80], [1080, -6, 90], [2650, -7, 120], [2900, -8, 130], [3250, -22, 140]], "e": [[400, 0, 70], [1700, -14, 80], [2600, -12, 100], [3200, -14, 120], [3580, -20, 120]], "i": [[290, 0, 40], [1870, -15, 90], [2800, -18, 100], [3250, -20, 120], [3540, -30, 120]], "o": [[400, 0, 40], [800, -10, 80], [2600, -12, 100], [2800, -12, 120], [3000, -26, 120]], "u": [[350, 0, 40], [600, -20, 60], [2700, -17, 100], [2900, -14, 120], [3300, -26, 120]]}, "bass": {"a": [[600, 0, 60], [1040, -7, 70], [2250, -9, 110], [2450, -9, 120], [2750, -20, 130]], "e": [[400, 0, 40], [1620, -12, 80], [2400, -9, 100], [2800, -12, 120], [3100, -18, 120]], "i": [[250, 0, 60], [1750, -30, 90], [2600, -16, 100], [3050, -22, 120], [3340, -28, 120]], "o": [[400, 0, 40], [750, -11, 80], [2400, -21, 100], [2600, -20, 120], [2900, -40, 120]], "u": [[350, 0, 40], [600, -20, 80], [2400, -32, 100], [2675, -28, 120], [2950, -36, 120]]}}
VOW = {"a": [[800, 1, 80], [1150, 0.5, 90], [2900, 0.25, 120]], "e": [[400, 1, 70], [1600, 0.35, 80], [2700, 0.25, 100]], "i": [[270, 1, 60], [2140, 0.3, 90], [2950, 0.2, 100]], "o": [[450, 1, 70], [800, 0.5, 80], [2830, 0.15, 100]], "u": [[325, 1, 50], [700, 0.25, 60], [2530, 0.1, 100]]}
GV_W = {"sawtooth": 0, "square": 1, "triangle": 2, "sine": 3, "pulse25": 4, "pulse12": 5, "pdreso": 6, "pdhollow": 7}
GV_OSC = 9
CAT = {"LEAD": ("L", 4), "HARD LEAD": ("L", 4), "ANTHEM": ("L", 4), "PAD": ("P", 5), "DREAM": ("P", 5),
       "CHORD": ("K", 6), "ARP": ("U", 13), "SUB": ("B", 2), "DRIVE": ("B", 2), "DIRTY": ("B", 2),
       "MELODIC": ("K", 3), "HARSH": ("F", 0), "DRONE": ("P", 5), "CHOIR": ("P", 5)}   # (OTHER stays empty: Felucca's test)


# PRESETS (ow_ui.c, FM-1 SK): the prototype's categories (CATLIST), in its order, each its sounds in
# its order; the firmware's list is KITS, these, then USER
CATLIST = [["DRIVE", ["ANALOG DRIVE", "EBM PULSE", "FUTURE PUNCH", "ROLLING SAW", "BUZZ BASS", "COLD SEQ", "SYNC DRIVE", "FM PUNCH", "ACID LINE", "DEEP PULSE"]], ["DIRTY", ["FUZZ WALL", "EBM GRIND", "INDUSTRIAL GRIT", "RASP", "FM CRUNCH", "SCREAM PULSE", "BITCRUSH BASS", "TAPE DRIVE"]], ["MELODIC", ["HOOK BASS", "PICK BASS", "CHORUS BASS", "FRETLESS", "TREBLE BASS", "SYNTH HOOK", "ROUND MELODY", "GOTH BASS"]], ["SUB", ["REESE", "SUB WEIGHT", "DARK MOOG", "DUB WOBBLE", "FM REESE", "HOLLOW SUB", "DEEP SQUARE", "NIGHT REESE"]], ["LEAD", ["NEON LEAD", "MOOG LEAD", "PROPHET SYNC", "COLD WAVE", "DARK HOOK", "CLEAR SKY", "BRASS HOOK", "GHOST WHISTLE", "PWM SWEET", "SILK SYNC", "ICE LEAD", "OCTAVE HOOK", "MINOR SQUARE", "TAPE LEAD", "HOLLOW FLUTE", "THEREMIN"]], ["ANTHEM", ["GLASS LEAD", "FUTURE ANTHEM", "CITY LIGHTS", "SKYLINE", "ANTHEM SAW", "HYMN LEAD", "STAR LEAD", "VOX ANTHEM"]], ["HARD LEAD", ["SYNC SCREAM", "FUZZ LEAD", "STEEL LEAD", "RAW ANALOG", "SCREECH", "BUZZ LEAD", "BITE PULSE", "FM SCREAM"]], ["PAD", ["JUNO PAD", "WALL OF SYNTH", "NIGHT DRIVE", "STRING MACHINE", "PWM STRINGS", "SUPERSAW PAD", "FROZEN STRINGS", "WARM POLY", "DARK SWELL", "COLD STRINGS", "POLY SWEEP", "GLASS PAD", "VELVET PAD", "SLOWDRIVE"]], ["STABS", ["DARK BRASS", "OB STAB", "POLY STAB", "STAB CLAV", "DUB CHORD", "FIFTH STAB", "ORGAN STAB", "BELL STAB", "FILTER CHORD", "POP STAB", "COLD STAB", "STRING STAB"]], ["PLUCKS", ["CRYSTAL ARP", "SAW ARP", "PLUCK", "SPIDER ARP", "DARK ARP", "HYPNO ARP", "PULSE SEQ", "GLASS MALLET", "DULCIMER", "BONE KALIMBA", "WIRE PLUCK", "ASH HARP", "GLASS BELL"]], ["CHOIR", ["CRYPT CHOIR", "OH CHOIR", "SYNTH CHOIR", "GHOST CHOIR", "ANGEL AAH", "MONK", "CHANT", "SIREN", "SPECTRE", "WHISPER", "BREATH", "HOLLOW VOX"]], ["DREAM", ["SMOKE EP", "COLD EP", "DREAM ORGAN", "TAPE STRINGS", "NOSTALGIA", "COMBO ORGAN", "CRYPT ORGAN", "CHAPEL ORGAN", "HALO ORGAN", "MUSIC BOX", "HARPSI", "FROST PAD"]], ["HARSH", ["GRINDER ORGAN", "ROBOT VOX", "RING LEAD", "METAL SHRIEK", "STATIC BURST", "RUST", "CHAINS", "FACTORY", "GEIGER", "STEAM", "RADIO GHOST", "SHORTWAVE"]], ["DRONE", ["DEEP DRONE", "GLASS DRONE", "DUST CHOIR", "RING HAZE", "SHIMMER PAD", "FIFTH DRONE", "VOID", "ORGAN DRONE", "WITCH CHOIR", "BOWED METAL", "HURDY DRONE", "SINGING BOWL", "RITUAL WIND", "TIDE", "THUNDER", "BELL TOLL"]]]


def h16(v):
    """a half float (IEEE binary16) as its 16 bits: the general voice's settings (gv_voice.c gv_h)"""
    return struct.unpack("<H", struct.pack("<e", float(v)))[0]


def gv_patch(p, pool):
    """voice()'s settings for one sound, as gv_voice.c reads them (its units: cents, Hz, seconds, Q in dB); the lists
    (FM layers, partials, resonators) appended to pool, the patch keeps where they start"""
    o = (p.get("osc") or [])[:GV_OSC]
    vib = p.get("vib") or [0, 0, 0, 0]
    trem = p.get("trem") or [0, 0]
    gate = p.get("gate") or [0, 0]
    flfo = p.get("flfo") or [0, 0]
    nz = p.get("noise") or [0, 0, 1]
    pd = p.get("pdrop") or [0, 0]
    fm = p.get("fm") or []
    parts = p.get("partials") or []
    reso = p.get("reso") or []
    ring = p.get("ring") or [0, 0]
    imp = p.get("imp") or {}
    bloom = p.get("bloom") or ["sine", 0, 0, 0]
    ks = p.get("ks") or {}
    drone = 1 if p.get("drone") else 0
    # the oscillators [wave, detune (cents), octave (semitones), level] in the pool too (Dec 1: a fixed 9 in the patch
    # was most of its size), then the lists below
    xo = len(pool)
    for q4 in o:
        pool += [GV_W[q4[0]], float(q4[1]) * p.get("detM", 1), float(q4[2]), float(q4[3])]
    x = len(pool)
    # FM (voice(): carrier f x cr, its detune +-fdet by the count of nodes before it (an odd count: + on every layer),
    # its pan +-.35 when there are layers; the modulator f x mr x FMRAT, its depth Hz x idx x brightness falling to 8 %
    # over dec / 3 (x mdecM)
    n0 = (1 if p.get("pdrop") or p.get("glide") else 0) + (1 if p.get("vib") else 0) + (2 if p.get("wob") else 0) + 1
    rm = [1, .5, 2, 3, 4, 7][p.get("ratio") or 0]
    for j, (cr, mr, idx, dec) in enumerate(fm):
        sgn = 1 if ((n0 + 2 * j) / 2) % 2 else -1
        pool += [cr, mr * rm, idx, dec * p.get("mdecM", 1), sgn * (p.get("fdet") or 0), sgn * .35 if len(fm) > 1 else 0]
    for r, l, dc in parts:
        pool += [r, l, dc]
    for r, q, l in reso:
        pool += [r, q, l]
    # formants (voice(): the vowel sequence, each vowel its bands [Hz (x the layer's detune), Q, gain]; then, with a
    # morph, the bands' starting Hz); the note's shift (fshift, ftrack) and the per-note vowel are gv_voice.c's
    fmt = p.get("fmt")
    seq = (fmt if isinstance(fmt, list) else [fmt]) if fmt else []
    nfb = 0
    if seq and p.get("vox"):
        L = len(p["vox"])

        def bands(v):
            out = []
            for li, ty in enumerate(p["vox"]):
                det = 1 + (li - (L - 1) / 2) * .03
                for ff, db, bw in (FMT5.get(ty) or FMT5["alto"])[v]:
                    out.append([ff * det, ff / bw, 10 ** (db / 20) * 2.4 / math.sqrt(L)])
            return out
        for v in seq:
            b = bands(v)
            nfb = len(b)
            for q3 in b:
                pool += q3
        if p.get("morph"):
            pool += [f for f, _, _ in bands(p["morph"][0])]
    elif seq:
        for v in seq:
            nfb = len(VOW[v])
            for ff, gg, bw in VOW[v]:
                pool += [ff, ff / bw, gg * 2.2]
    morph = p.get("morph") or [0, 0]
    return dict(
        name=p["name"], nosc=len(o), nfm=len(fm), npart=len(parts), nreso=len(reso), x=x, xo=xo,
        uni=int(p["uni"][0]) if p.get("uni") else 1, us=(p["uni"][1] if p.get("uni") else 0) * p.get("detM", 1),
        spread=.8 if p.get("spread") is None else p["spread"],
        ana=p.get("ana") if p.get("ana") is not None else 3, drift=0 if drone else p.get("drift") or 0,
        vibhz=vib[0], vibct=vib[1], vibdel=vib[2] if len(vib) > 2 else 0, vibsq=1 if len(vib) > 3 and vib[3] else 0,
        wob=p.get("wob") or 0, pdrop=pd[0] * 100, pdtau=pd[1] / 3 if pd[1] else 0, glide=p.get("glide") or 0,
        sub=p.get("sub") or 0, nlvl=nz[0], nfreq=nz[1], nq=nz[2], ntrack=1 if p.get("ntrack") else 0,
        ncol={"pink": 1, "brown": 2}.get(p.get("ncol"), 0),
        dist=p.get("dist") or 0, crush=p.get("crush") or 0, growl=p.get("growl") or 0,
        cut=p.get("cut") or 0, res=p.get("res") or 0, fenv=(p.get("fenv") or 0) * p.get("fenvM", 1),
        fA=p.get("fA") or 0, fD=p.get("fD") or 0, fS=p.get("fS") or 0,
        f24=1 if p.get("f24") else 0, flfohz=0 if drone else flfo[0], flfod=0 if drone else flfo[1],
        A=p["A"], D=p["D"], S=p["S"], R=p["R"], amp=.32 * p.get("gain", 1),
        body=p.get("body") or 0, tremhz=trem[0], tremd=trem[1], tremsq=1 if len(trem) > 2 and trem[2] == "sq" else 0,
        gatebeats=gate[0], gated=gate[1],
        rmul=p.get("rmul") or 1, ring0=ring[0], ringmix=ring[1],
        imprate=imp.get("rate", 0), implvl=imp.get("lvl", 0), impburst=1 if imp.get("burst") else 0,
        bloomw=GV_W[bloom[0]], bloomsemi=bloom[1], bloomlvl=bloom[2], bloomsec=bloom[3],
        ksdec=ks.get("dec", 0), ksbr=ks.get("br", 0), tr=p.get("tr") or 0,
        nfb=nfb, nseq=len(seq), fvox=1 if p.get("vox") else 0, ftrack=1 if p.get("ftrack") else 0,
        morphed=1 if p.get("morph") and p.get("vox") else 0, drone=drone,
        fsh=p.get("fshift") or 1, mtau=(morph[1] or .3) / 3 if p.get("morph") else 0, vstep=p.get("vstep") or 0,
        fbody=(p.get("body") or 0) if p.get("vox") else 0, breath=p.get("breath") or 0,
        evo=p.get("evo") if p.get("evo") is not None else 1, edrift=p.get("drift") or 6)


GV_FIELDS = ["nosc", "nfm", "npart", "nreso", "x", "xo", "uni", "us", "spread", "ana", "drift", "vibhz", "vibct", "vibdel",
             "vibsq", "wob", "pdrop", "pdtau", "glide", "sub", "nlvl", "nfreq", "nq", "ntrack", "ncol", "dist", "crush",
             "growl", "cut", "res", "fenv", "fA", "fD", "fS", "f24", "flfohz", "flfod", "A", "D", "S", "R", "amp", "body",
             "tremhz", "tremd", "tremsq", "gatebeats", "gated", "rmul", "ring0", "ringmix", "imprate", "implvl",
             "impburst", "bloomw", "bloomsemi", "bloomlvl", "bloomsec", "ksdec", "ksbr", "tr",
             "nfb", "nseq", "fvox", "ftrack", "morphed", "drone", "fsh", "mtau", "vstep", "fbody", "breath", "evo", "edrift"]
GV_INT = {"nosc", "nfm", "npart", "nreso", "x", "xo", "uni", "vibsq", "ntrack", "ncol", "f24", "tremsq", "impburst", "bloomw",
          "nfb", "nseq", "fvox", "ftrack", "morphed", "drone"}


def pd_tables():
    """pdreso / pdhollow (pwave: 63 harmonics, sine terms, Web Audio's normalisation to a peak of 1), as
    256-point tables with 64, 32, 16, 8, 4 harmonics (gv_voice.c takes the fullest under 20 kHz at the note): int16 at half
    scale (1.0 = 16384: the fewer harmonics, the higher a peak can be)"""
    out = []
    for name in ("pdreso", "pdhollow"):
        im = [0.0] * 64
        for n in range(1, 64):
            im[n] = (.45 / n + .9 * math.exp(-((n - 7) / 2.2) ** 2)) if name == "pdreso" else \
                    (1 / n ** 1.25 if n % 2 else .12 / n)
        full = [sum(im[n] * math.sin(2 * math.pi * n * i / 2048) for n in range(1, 64)) for i in range(2048)]
        pk = max(abs(v) for v in full)
        lv = []
        for cap in (63, 32, 16, 8, 4):
            lv.append([round(16384 * sum(im[n] * math.sin(2 * math.pi * n * i / 256) for n in range(1, cap + 1)) / pk)
                       for i in range(256)])
        out.append(lv)
    return out


def q(v, bits=15):
    return int(round(v * (1 << bits)))


def patch(p):
    """avVoice's P (the parts that do not depend on the note or velocity), as floats: the C voice
    (sy_voice.c, on the FPU) follows the prototype's AVoice line by line"""
    A, B = p.get("oA") or {}, p.get("oB") or {}
    U = max(1, min(7, int(p["uni"][0]) if p.get("uni") else 1))
    det = (p["uni"][1] if p.get("uni") else 0) * p.get("detM", 1)
    spread = .8 if p.get("spread") is None else p["spread"]
    gl, gr, xs = [], [], []
    for i in range(7):
        if i < U:
            x = i / (U - 1) * 2 - 1 if U > 1 else 0
            pan = x * spread
            gl.append(math.sqrt((1 - pan) / 2) * math.sqrt(2) / math.sqrt(U))
            gr.append(math.sqrt((1 + pan) / 2) * math.sqrt(2) / math.sqrt(U))
            xs.append((A.get("semi") or 0) * 100 + x * det)        # cents (the random part: the C voice's)
        else:
            gl.append(0.0)
            gr.append(0.0)
            xs.append(0.0)
    res = p["res"]
    pwm = p.get("pwm") or [0, 0]
    vib = p.get("vib") or [0, 0, 0]
    scoop = p.get("pdrop")
    gate = p.get("gate") or [0, 0]
    drive = p.get("drive") if p.get("drive") is not None else .6
    return dict(
        name=p["name"], uni=U, gl=gl, gr=gr, xs=xs,
        ana=p.get("ana") if p.get("ana") is not None else 3,
        aw=AVW[A.get("w", "saw")], apw=A.get("pw", .5), alvl=A.get("lvl", .7),
        bw=AVW[B.get("w", "saw")], bpw=B.get("pw", .5), blvl=B.get("lvl", 0),
        bct=(B.get("semi") or 0) * 100 + (B.get("fine") or 0),
        sync=1 if p.get("sync") else 0,
        pmenv=(p.get("pm") or {}).get("env", 0), pmb=(p.get("pm") or {}).get("b", 0),
        sub=p.get("sub") or 0, nz=p.get("nz") or 0, pwmhz=pwm[0], pwmd=pwm[1],
        cut=max(20, p["cut"]), fenv=p["fenv"] * p.get("fenvM", 1),
        key=p.get("key") if p.get("key") is not None else .5, k=4 * min(.96, max(0, (res - .7) / 12)),
        drive=drive, sc=1 / (2 * drive),
        atk=1 / max(1, p["A"] * SR), dk=1 - math.exp(-1 / (max(.002, p["D"]) * SR / 4)), sus=p["S"],
        fatk=1 / max(1, p["fA"] * SR), fdk=1 - math.exp(-1 / (max(.002, p["fD"]) * SR / 4)), fsus=p["fS"],
        relk=math.exp(-1 / (max(.005, p["R"]) * SR / 5)),
        vibhz=vib[0], vibct=vib[1], vibdel=vib[2] * SR,
        wob=p.get("wob") or 0,
        scoop=scoop[0] * 100 if scoop else 0, scoopk=math.exp(-1 / (scoop[1] * SR / 3)) if scoop else 0,
        gate_beats=gate[0], gated=gate[1], body=p.get("body") or 0, amp=.32 * p.get("gain", 1),
        glide=p.get("glide") or 0,
        spread=spread, det=det, asemi=(A.get("semi") or 0) * 100,
        # the times the coefficients come from (SY_HP: sy_patch_get builds atk dk .. again in C)
        At=p["A"], Dt=p["D"], fAt=p["fA"], fDt=p["fD"], Rt=p["R"], vibdel_s=vib[2], scoop_t=scoop[1] if scoop else 0,
    )


FIELDS = ["uni", "ana", "aw", "apw", "alvl", "bw", "bpw", "blvl", "bct", "sync", "pmenv", "pmb", "sub", "nz", "pwmhz",
          "pwmd", "cut", "fenv", "key", "k", "drive", "sc", "atk", "dk", "sus", "fatk", "fdk", "fsus", "relk", "vibhz",
          "vibct", "vibdel", "wob", "scoop", "scoopk", "gate_beats", "gated", "body", "amp", "spread", "det", "asemi"]


# SY_HP: every sound as half floats (sy_voice.c sy_hpatch_t, in this order), the per-sample coefficients built again
# from their times at note on (sy_patch_get): half the flash of the floats (Dec 1)
SY_HF = ["ana", "apw", "alvl", "bpw", "blvl", "bct", "pmenv", "pmb", "sub", "nz", "pwmhz", "pwmd", "cut", "fenv", "key",
         "k", "drive", "At", "Dt", "sus", "fAt", "fDt", "fsus", "Rt", "vibhz", "vibct", "vibdel_s", "wob", "scoop",
         "scoop_t", "gate_beats", "gated", "body", "amp", "spread", "det", "asemi"]


def cf(v):
    if isinstance(v, int):
        return str(v)
    t = f"{float(v):.9g}"
    return (t if any(c in t for c in ".e") else t + ".0") + "f"


def main():
    out = Path(sys.argv[1])
    L = ["/* generated by tools/gen_sy_tables.py: the prototype's analog voice (sy_voice.c) */", "#pragma once", ""]
    # the ladder's G = g / (1 + g), g = tan(pi fc / rate), over log2(fc) in 1/32 octaves from 16 Hz (Q15): at twice
    # the sample rate (the prototype's, SY_G2) and at the sample rate (SY_G1, the cheaper option; fc to .45 of it)
    lo, hi = 4.0, math.log2(SR2 * .45)
    n = int((hi - lo) * 32) + 2
    L.append(f"#define SY_G_LO 4  /* log2(16 Hz) */\n#define SY_G_N {n}")
    for name, rate in (("SY_G2", SR2), ("SY_G1", SR)):
        g = []
        for i in range(n):
            fc = min(rate * .45, 2 ** (lo + i / 32))
            t = math.tan(math.pi * fc / rate)
            g.append(q(t / (1 + t)))
        L.append(f"static const uint16_t {name}[SY_G_N] = {{" + ",".join(map(str, g)) + "};")
    # 2^(i / 256), i = 0..256, Q30
    L.append("static const uint32_t SY_EXP2[257] = {" + ",".join(str(q(2 ** (i / 256), 30)) for i in range(257)) + "};")
    # log2(1 + i / 256), i = 0..256, Q16
    L.append("static const uint32_t SY_LOG2[257] = {" + ",".join(str(q(math.log2(1 + i / 256), 16)) for i in range(257)) + "};")
    # velocity (avVoice's caller, voice()): the level (v / 100)^1.6, Q12; the filter envelope's brightness .45 + .55 v / 127, Q15
    L.append("static const float SY_VG[128] = {" + ",".join(cf((max(1, v) / 100) ** 1.6) for v in range(128)) + "};")
    L.append("static const float SY_VB[128] = {" + ",".join(cf(.45 + .55 * max(1, v) / 127) for v in range(128)) + "};")
    P = [patch(s) for s in SOUNDS]
    L.append(f"#define SY_NSOUND {len(P)}")
    L.append("static const char *const SY_NAME[SY_NSOUND] = {" + ",".join(f'"{p["name"]}"' for p in P) + "};")
    L.append("static const sy_hpatch_t SY_HP[SY_NSOUND] = {")
    for p in P:
        L.append(f"    {{{p['uni']}, {p['aw']}, {p['bw']}, {p['sync']}, {{{','.join(str(h16(p[k])) for k in SY_HF)}}}}},"
                 f"   /* {p['name']} */")
    L.append("};")
    # the general voice's sounds (gv_voice.c): engine 14 (SYNTH 2), SND 0 .. GV_N - 1
    pool = []
    G = [gv_patch(p, pool) for p in GV_SOUNDS]
    L.append(f"#define GV_N {len(G)}")
    L.append("static const char *const GV_NAME[GV_N] = {" + ",".join(f'"{g["name"]}"' for g in G) + "};")
    L.append("static const gv_patch_t GV_PATCH[GV_N] = {")
    for g in G:
        f = ", ".join(f".{k} = {g[k] if k in GV_INT else h16(g[k])}" for k in GV_FIELDS)
        L.append(f"    {{{f}}},   /* {g['name']} */")
    L.append("};")
    L.append(f"static const uint16_t GV_X[{max(1, len(pool))}] = {{" + ",".join(str(h16(v)) for v in pool or [0]) + "};")
    T = pd_tables()
    L.append("static const int16_t GV_PD[2][5][256] = {" + ",".join(
        "{" + ",".join("{" + ",".join(map(str, lv)) + "}" for lv in t) + "}" for t in T) + "};")
    # the presets (the engine's PRESETS list): SND = the sound, the sends as the prototype's (FX: DIST, CHORUS, DELAY,
    # REVERB, 0..1 x 127), MONO, the suggested pattern; and their PRESETS categories
    for tab, n, rows in (("SY_PRESETS", "SY_NSOUND", list(zip(SOUNDS, P))), ("GV_PRESETS", "GV_N", list(zip(GV_SOUNDS, G)))):
        L.append(f"static const preset_t {tab}[{n}] = {{")
        for i, (snd, p) in enumerate(rows):
            ch, dl, rv = (round(127 * min(1, max(0, snd.get(k) or 0))) for k in ("ch", "dl", "rv"))
            cat, pat = CAT.get(snd.get("cat"), ("O", 0))
            L.append(f'    {{"{p["name"]}", {{{i}, 0, 0, 0, 0, 0, 0, 0}}, {{0, 0, 0, 0}}, 0, {1 if snd.get("mono") else 0}, '
                     f'FX(0, {ch}, {dl}, {rv}), PAT({pat})}},')
        L.append("};")
    L.append('#define SY_CATS "' + "".join(CAT.get(s.get("cat"), ("O", 0))[0] for s in SOUNDS) + '"')
    L.append('#define GV_CATS "' + "".join(CAT.get(s.get("cat"), ("O", 0))[0] for s in GV_SOUNDS) + '"')
    # the PRESETS list: (category, engine 13 SYNTH / 14 SYNTH 2, its preset), every sound once
    # (Dec 3) the library (tools/library.py): SYNTH 2's sounds by name, the other engines' programs as their place in
    # the trimmed banks (tools/trim_banks.py keeps the picks in the library's order); SYNTH's own sounds are not listed
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from library import LIBRARY
    gv = {g["name"]: i for i, g in enumerate(G)}
    ENG = {"P6": 15, "JU": 16, "JP": 17, "FM": 18, "MD": 19, "OB": 20, "DR": 21, "EN": 22, "F6": 12}
    import library
    KEPT = getattr(library, "ENGINES", {})                 # the style's own engines: {code: number}, banks kept whole
    ENG.update(KEPT)
    # a program's place: the library's order, those marked "late" after all the others, as tools/trim_banks.py stores them
    nth, at = {k: 0 for k in ENG}, {}
    for late in (0, 1):
        for _, sounds in LIBRARY:
            for snd in sounds:
                if isinstance(snd, tuple) and bool(len(snd) > 3 and snd[3].get("late")) == bool(late):
                    at[id(snd)] = nth[snd[0]]
                    nth[snd[0]] += 1
    rows = []
    for ci, (c, sounds) in enumerate(LIBRARY):
        for snd in sounds:
            if isinstance(snd, tuple) and (snd[0] in ("DR", "EN", "F6", "MD", "OB") or snd[0] in KEPT):   # (Caravel's: kept whole, the factory place)
                rows.append((ci, ENG[snd[0]], snd[1]))
            elif isinstance(snd, tuple):
                rows.append((ci, ENG[snd[0]], at[id(snd)]))
            else:
                rows.append((ci, 14, gv[snd]))
    assert len(rows) == len({(e, k) for _, e, k in rows}), "LIBRARY: every sound once"
    L.append(f"#define OW_NCAT {len(LIBRARY)}")
    L.append("static const char *const OW_CAT[OW_NCAT] = {" + ",".join(f'"{c}"' for c, _ in LIBRARY) + "};")
    L.append(f"#define OW_NLIST {len(rows)}")
    L.append("static const uint8_t OW_LIST[OW_NLIST][3] = {" + ",".join(f"{{{c},{e},{k}}}" for c, e, k in rows) + "};")
    out.write_text("\n".join(L) + "\n")


if __name__ == "__main__":
    main()
