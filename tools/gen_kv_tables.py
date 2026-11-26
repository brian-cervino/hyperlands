#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the kit voices' tables (firmware/src/kv_voice.c) from the prototype's kits (tools/kits_ref.py KIT_DEFS, the
same data its reference renders), and SK-ONE CRUNCH's numbers (sk_voice.c). At 44.1 kHz.

  tools/gen_kv_tables.py OUT.h

A drum is one or two layers (a "mix" recipe: two, the second at its gain), then a room (a "room" recipe), then the kit's
level (kits.js norm: the drum's peak, measured here) with its fade at the end. A layer is one of kits.js's drum functions
as data: an oscillator (a swept sine, two sines, six square waves), a noise (kits.js's own LCG and seed, so the same
values), up to two filters (its biquads as trapezoidal SVFs), and its envelopes. Times as taus in microseconds (the voice
makes them per-block decays, DECAY scaling them) or as sample counts.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kits_ref  # noqa: E402
import gen_sk_tables  # noqa: E402

SR = 44100
HEADROOM = gen_sk_tables.HEADROOM   # (the same level as SK-ONE)
KITS = ["ANALOG 80", "RHYTHM 78", "ELECTRO 09", "NEON 84", "COLD MACHINE"]
# the lanes' names (5 letters) and their 2-letter column names, from kits.js's short names
NAME5 = {"K": "KICK", "S": "SNARE", "CH": "HATCL", "OH": "HATOP", "CY": "CYM", "LT": "LOTOM", "HT": "HITOM",
         "CP": "CLAP", "CL": "CLAVE", "LC": "LCNGA", "HC": "HCNGA", "TB": "TAMB"}
SHORT = {"ANALOG 80": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"], "RHYTHM 78": ["K", "S", "CH", "OH", "CY", "LC", "HC", "CL"],
         "ELECTRO 09": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"], "NEON 84": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"],
         "COLD MACHINE": ["K", "S", "CH", "OH", "TB", "LT", "HT", "CP"]}
OSC_NONE, OSC_SWEEP, OSC_TWO, OSC_SQ = 0, 1, 2, 3
NE_NONE, NE_CONST, NE_EXP, NE_RAMP = 0, 1, 2, 3
PE_ONE, PE_EXP, PE_GATE, PE_CLAP, PE_ATT = 0, 1, 2, 3, 4


def us(rate):
    """exp(-t * rate) as a tau in microseconds (0: none)"""
    return round(1e6 / rate) if rate else 0


def first_at(sec):
    """the first sample i with i / SR >= sec (kits.js compares times)"""
    i = max(0, math.floor(sec * SR) - 2)
    while i / SR < sec:
        i += 1
    return i


def inc(f):
    return round(f / SR * 2 ** 32) & 0xFFFFFFFF


def layer(block, a):
    L = dict(osc=OSC_NONE, inc=[0] * 6, g=[0, 0], tau_t=0, tau_sw=0, swell=0, ramp=0, seed=0, ng=0, nenv=NE_NONE,
             tau_n=0, fall=0, filt=[], post=PE_ONE, tau_p=0, gate=0, gfade=0, glvl=0, bursts=0, bstart=[0] * 4, t0=0,
             tlvl=0, tau_tail=0, att=0, drive=0, dinv=0, n=0)
    length = a.get("length")
    if block == "kick":
        f, f0, k, dec = a.get("f", 50), a.get("f0", 150), a.get("k", 35), a.get("dec", 6)
        length = a.get("length", .6)
        L.update(osc=OSC_SWEEP, inc=[inc(f), inc(f0 - f) if f0 > f else 0, 0, 0, 0, 0], g=[4096, 0], tau_t=us(dec),
                 tau_sw=us(k), seed=7, ng=round(a.get("click", .2) * 4096), nenv=NE_RAMP, ramp=first_at(.004))
        if a.get("swell"):
            L["swell"] = round(a["swell"] * SR)
        d = a.get("drive", 1)
        if d > 1:
            L["drive"], L["dinv"] = round(d * 4096), round(4096 / math.tanh(d))
    elif block == "tone":
        f, f0, k, dec = a.get("f", 200), a.get("f0", 0), a.get("k", 20), a.get("dec", 8)
        f0 = f0 or f
        length = a.get("length", .5)
        L.update(osc=OSC_SWEEP, inc=[inc(f), inc(f0 - f) if f0 > f else 0, 0, 0, 0, 0], g=[4096, 0], tau_t=us(dec),
                 tau_sw=us(k) if f0 != f else 0)
        if a.get("noise"):
            L.update(seed=11, ng=round(a["noise"] * 4096), nenv=NE_EXP, tau_n=us(a.get("ndec", 40)))
    elif block == "snare":
        nmix = a.get("nmix", .6)
        length = a.get("length", .35)
        L.update(osc=OSC_TWO, inc=[inc(a.get("f1", 185)), inc(a.get("f2", 330)), 0, 0, 0, 0],
                 g=[round(.6 * (1 - nmix) * 4096), round(.4 * (1 - nmix) * 4096)], tau_t=us(a.get("tdec", 20)),
                 seed=23, ng=round(nmix * 2 * 4096), nenv=NE_CONST,
                 filt=[("bp", a["bp"], 1.2)] if a.get("bp") else [("hp", a.get("hp", 1200), .7)],
                 post=PE_EXP, tau_p=us(a.get("ndec", 12)))
        if a.get("gate"):
            L.update(post=PE_GATE, gate=first_at(a["gate"]), gfade=round(.012 * SR), glvl=round(.55 * 32768))
    elif block == "metal":
        fr = a.get("fr") or kits_ref.METAL_FR
        length = a.get("length", .12)
        L.update(osc=OSC_SQ, inc=[inc(f * 2.7) for f in fr] + [0] * (6 - len(fr)), g=[round(16384 / len(fr)), len(fr)],
                 fall=1, post=PE_EXP, tau_p=us(a.get("dec", 50)),
                 filt=[("bp", a["bp"], a.get("q", 1))] if a.get("bp") else [("hp", a.get("hp", 7000), .7)] * 2)
        if a.get("noise"):
            L.update(seed=31, ng=round(a["noise"] * 4096), nenv=NE_CONST)
    elif block == "noise_hit":
        length = a.get("length", .15)
        L.update(seed=41, ng=4096, nenv=NE_CONST, post=PE_EXP, tau_p=us(a.get("dec", 40)),
                 filt=[("hp", a["hp"], .7)] if a.get("hp") else [("bp", a.get("bp", 8000), a.get("q", 4))])
    elif block == "clap":
        bursts, gap, gate = a.get("bursts", 3), a.get("gap", .011), a.get("gate", 0)
        length = a.get("length", .35)
        L.update(seed=53, ng=4096, nenv=NE_CONST, filt=[("bp", a.get("bp", 1100), a.get("q", 2))], post=PE_CLAP,
                 bursts=bursts, bstart=[first_at(b * gap) for b in range(bursts)] + [0] * (4 - bursts),
                 t0=first_at(bursts * gap))
        if gate:
            L.update(gate=first_at(bursts * gap + gate) - first_at(bursts * gap), gfade=round(.012 * SR),
                     glvl=round(.5 * 32768))
        else:
            L.update(tlvl=round(.6 * 32768), tau_tail=us(a.get("tail", 16)))
    elif block == "shaker":
        length = a.get("length", .14)
        L.update(seed=83, ng=4096, nenv=NE_CONST, filt=[("bp", a.get("bp", 6500), 1.5)], post=PE_ATT,
                 att=round(a.get("att", .015) * SR), tau_p=us(a.get("dec", 25)))
    L["n"] = math.floor(SR * length)
    L["filt"] = [gen_sk_tables.svf(*f) for f in L["filt"]]
    return L


def drum(rec):
    """the layers, their gains, the room (or None)"""
    if rec[0] == "room":
        ls, gs, _ = drum(rec[1])
        return ls, gs, rec[2]
    if rec[0] == "mix":
        a, ga, _ = drum(rec[1])
        b, gb, _ = drum(rec[2])
        return a + b, ga + [round(rec[3] * 4096)], None
    return [layer(rec[0], rec[1])], [4096], None


def main():
    out = Path(sys.argv[1])
    L = ["/* generated by tools/gen_kv_tables.py from the prototype's kits (tools/kits_ref.py KIT_DEFS): do not edit */",
         "#ifndef KV_TABLES_H", "#define KV_TABLES_H",
         f"#define KV_NKIT {len(KITS)}", "#define KV_TAPS 6", ""]
    layers, drums, names, abbr = [], [], [], []
    for kit in KITS:
        row = []
        for lane, (peak, rec) in enumerate(kits_ref.KIT_DEFS[kit]):
            ls, gs, rm = drum(rec)
            raw = kits_ref.render(rec)
            n = len(raw)
            p = max(abs(v) for v in raw)
            d = dict(layer=len(layers), nl=len(ls), lg=gs + [0] * (2 - len(gs)), n=n, fade=min(n, math.floor(n * .02) + 8),
                     gain=round(peak / p * HEADROOM * 2 * 4096), room=0, rlp=(0, 0, 0, 0, 0), rmix=0)
            if rm:
                d.update(room=1, rlp=gen_sk_tables.svf("lp", rm.get("lp", 5000), .7), rmix=round(rm.get("mix", .18) * 4096))
            layers += ls
            row.append(d)
        drums.append(row)
        names.append([NAME5[s] for s in SHORT[kit]])
        abbr.append(SHORT[kit])
    L.append("typedef struct { uint8_t kind; int16_t a1, a2, a3, k; } kv_filt_t;")
    L.append("""typedef struct {
    uint8_t osc, nenv, post, fall, nf, bursts;
    uint16_t swell, ramp, gate, gfade, t0, att;
    int16_t g[2], ng, glvl, tlvl, drive, dinv;
    uint16_t bstart[4];
    uint32_t seed, n, tau_t, tau_sw, tau_n, tau_p, tau_tail;
    uint32_t inc[6];
    kv_filt_t f[2];
} kv_layer_t;
typedef struct {
    uint16_t layer;
    uint8_t nl, room;
    int16_t lg[2], gain, rmix;
    uint32_t n;
    uint16_t fade;
    kv_filt_t rlp;
} kv_drum_t;""")
    L.append(f"static const kv_layer_t KV_LAYER[{len(layers)}] = {{")
    for l in layers:
        f = l["filt"] + [(0, 0, 0, 0, 0)] * (2 - len(l["filt"]))
        L.append("    {%d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, %d, {%d, %d}, %d, %d, %d, %d, %d, {%s}, %du, %du, %du, %du, %du, "
                 "%du, %du, {%s}, {%s}}," % (
                     l["osc"], l["nenv"], l["post"], l["fall"], len(l["filt"]), l["bursts"], l["swell"], l["ramp"], l["gate"],
                     l["gfade"], l["t0"], l["att"], l["g"][0], l["g"][1], l["ng"], l["glvl"], l["tlvl"], l["drive"], l["dinv"],
                     ", ".join(map(str, l["bstart"])), l["seed"], l["n"], l["tau_t"], l["tau_sw"], l["tau_n"], l["tau_p"],
                     l["tau_tail"], ", ".join(f"{v}u" for v in l["inc"]),
                     ", ".join("{%d, %d, %d, %d, %d}" % x for x in f)))
    L.append("};")
    L.append(f"static const kv_drum_t KV_DRUM[KV_NKIT][8] = {{")
    for k, row in enumerate(drums):
        L.append(f"    {{   /* {KITS[k]} */")
        for d in row:
            L.append("        {%d, %d, %d, {%d, %d}, %d, %d, %du, %d, {%d, %d, %d, %d, %d}}," % (
                d["layer"], d["nl"], d["room"], d["lg"][0], d["lg"][1], d["gain"], d["rmix"], d["n"], d["fade"], *d["rlp"]))
        L.append("    },")
    L.append("};")
    taps = [[.007, .5], [.013, .38], [.021, .3], [.034, .22], [.047, .16], [.063, .1]]
    L.append("static const uint16_t KV_TAP_N[KV_TAPS] = {" + ", ".join(str(math.floor(t * SR)) for t, _ in taps) + "};")
    L.append("static const int16_t KV_TAP_G[KV_TAPS] = {" + ", ".join(str(round(g * 4096)) for _, g in taps) + "};")
    L.append(f"#define KV_ROOMN {math.floor(.063 * SR) + 1}")
    L.append("static const char *const KV_NAME[KV_NKIT][8] = {" + ", ".join(
        "{" + ", ".join(f'"{s}"' for s in r) + "}" for r in names) + "};")
    L.append("static const char *const KV_ABBR[KV_NKIT][8] = {" + ", ".join(
        "{" + ", ".join(f'"{s}"' for s in r) + "}" for r in abbr) + "};")
    # SK-ONE CRUNCH (sk_voice.c): kits_ref.crunch at the drum's level (HEADROOM, as sk_tables.h)
    peak = [.89, .86, .56, .42, .41, .96, .84, .56]
    lens = [len(x) for x in kits_ref.CHECK["SK-ONE CRUNCH"]] if False else [c[0] for c in kits_ref.CHECK["SK-ONE CRUNCH"]]
    pk = [p * HEADROOM * 32768 for p in peak]
    L.append("static const uint16_t SK_CRUNCH_N[8] = {" + ", ".join(map(str, lens)) + "};")
    L.append("static const uint16_t SK_CRUNCH_INV[8] = {" + ", ".join(str(round(127 / v * (1 << 20))) for v in pk) + "};")
    L.append("static const uint32_t SK_CRUNCH_STEP[8] = {" + ", ".join(str(round(v / 127 * 256)) for v in pk) + "};")
    L.append("static const kv_filt_t SK_CRUNCH_LP = {%d, %d, %d, %d, %d};" % gen_sk_tables.svf("lp", 9380 * .45, .7071))
    L.append("#endif")
    out.write_text("\n".join(L) + "\n")
    print(f"kv tables: {len(KITS)} kits, {len(layers)} layers -> {out}")


if __name__ == "__main__":
    main()
