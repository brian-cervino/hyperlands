#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM-1 SK: the kit voices' tables (firmware/src/kv_voice.c) from the prototype's kits (tools/kits_ref.py KIT_DEFS, the
same data its reference renders). At 44.1 kHz.

  tools/gen_kv_tables.py OUT.h

A drum is one or two layers (a "mix" recipe: two, the second at its gain), then the kit's level (kits.js norm: the
drum's peak, measured here) with its fade at the end. A layer is one of kits.js's drum functions as data: an oscillator
(a swept sine or square, one or two sines, six square waves, up to five decaying partials, the scrape's four wobbling
sines), a noise (kits.js's own LCG and seed, so the same values; or the crackle's dust), up to two filters (its biquads as
trapezoidal SVFs) and its envelopes; then, as its recipe wraps it, a bit crush, a stutter (copies of its start), a room
(six early reflections). Times as taus in microseconds (the voice makes them per-block decays, DECAY scaling them) or as
sample counts.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kits_ref  # noqa: E402
import gen_sk_tables  # noqa: E402

SR = 44100
HEADROOM = gen_sk_tables.HEADROOM   # (the same level as SK-ONE)
KITS = [k for k in kits_ref.EXTRA_KITS if k != "SK-ONE"]   # (the style's, in its order: styles/<STYLE>/kits.py)
# the lanes' names (5 letters) and their 2-letter column names, from kits.js's short names
NAME5 = {"K": "KICK", "S": "SNARE", "CH": "HATCL", "OH": "HATOP", "CY": "CYM", "LT": "LOTOM", "HT": "HITOM",
         "CP": "CLAP", "CL": "CLAVE", "LC": "LCNGA", "HC": "HCNGA", "TB": "TAMB", "BS": "BRUSH", "TK": "TICK",
         "SH": "SHAKE", "CR": "CRAKL", "BL": "BLIP", "ZP": "ZAP", "GL": "GLTCH", "MC": "MICRO", "ST": "STUTR",
         "BH": "HISS", "TH": "THUMP", "BP": "BEEP", "PP": "POP", "MS": "METAL", "SC": "SCRAP", "PI": "PIPE",
         "AN": "ANVIL", "SL": "SLAM", "CG": "CLANG", "HM": "HAMMR", "HI": "HIT", "RD": "RIDE", "XS": "XSTCK"}
SHORT = {"ANALOG 80": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"], "RHYTHM 78": ["K", "S", "CH", "OH", "CY", "LC", "HC", "CL"],
         "ELECTRO 09": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"], "NEON 84": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"],
         "COLD MACHINE": ["K", "S", "CH", "OH", "TB", "LT", "HT", "CP"],
         "GLITCH POP": ["K", "BS", "TK", "SH", "CR", "BL", "ZP", "GL"], "MICRO CUTS": ["K", "S", "MC", "ST", "BH", "TH", "BP", "PP"],
         "INDUSTRIAL": ["K", "S", "CH", "OH", "CG", "HM", "HI", "SL"], "ACOUSTIC": ["K", "S", "CH", "OH", "RD", "LT", "HT", "XS"],
         "BODY": ["K", "S", "CH", "OH", "MS", "LT", "HT", "CP"], "ITALO": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"],
         "WITCH": ["K", "S", "CH", "OH", "CY", "LT", "HT", "CP"]}
NAME5.update(getattr(kits_ref._KITS, "NAME5", {}))         # (a style names its own kits' lanes: its kits.py NAME5, SHORT)
SHORT.update(getattr(kits_ref._KITS, "SHORT", {}))
OSC_NONE, OSC_SWEEP, OSC_TWO, OSC_SQ, OSC_PART, OSC_SCRAPE = 0, 1, 2, 3, 4, 5
NE_NONE, NE_CONST, NE_EXP, NE_RAMP, NE_CRACKLE = 0, 1, 2, 3, 4
PE_ONE, PE_EXP, PE_GATE, PE_CLAP, PE_ATT, PE_SCRAPE = 0, 1, 2, 3, 4, 5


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


def lcg_after(seed, n):
    """kits.js rng(seed)'s state after n values"""
    s = seed & 0xFFFFFFFF
    for _ in range(n):
        s = (s * 1664525 + 1013904223) & 0xFFFFFFFF
    return s


def new_layer():
    return dict(osc=OSC_NONE, inc=[0] * 8, poff=[0] * 8, g=[0, 0], np=0, pa=[0] * 7, ptau=[0] * 7, sq=0, psw=0, pspan=0,
                nbank=0, bank=[], tau_t=0,
                tau_sw=0, swell=0, ramp=0, seed=0, seed2=0, ng=0, nenv=NE_NONE, imp=0, dens=0, tau_n=0, fall=0, filt=[],
                post=PE_ONE, tau_p=0, gate=0, gfade=0, glvl=0, bursts=0, bstart=[0] * 4, t0=0, tlvl=0, tau_tail=0, att=0,
                drive=0, dinv=0, crsh=0, crst=0, stn=0, stgate=0, st9=0, stoff=[0] * 3, stg=[0] * 3, room=0,
                rlp=(0, 0, 0, 0, 0), rmix=0, n=0, nout=0)


def layer(block, a):
    L = new_layer()
    if block == "kick":
        f, f0, k, dec = a.get("f", 50), a.get("f0", 150), a.get("k", 35), a.get("dec", 6)
        length = a.get("length", .6)
        L.update(osc=OSC_SWEEP, inc=[inc(f), inc(f0 - f), 0, 0, 0, 0], g=[4096, 0], tau_t=us(dec), tau_sw=us(k),
                 seed=7, ng=round(a.get("click", .2) * 4096), nenv=NE_RAMP, ramp=first_at(.004))
        if a.get("swell"):
            L["swell"] = round(a["swell"] * SR)
        d = a.get("drive", 1)
        if d > 1:
            L["drive"], L["dinv"] = round(d * 4096), round(4096 / math.tanh(d))
    elif block == "tone":
        f, f0, k, dec = a.get("f", 200), a.get("f0", 0), a.get("k", 20), a.get("dec", 8)
        f0 = f0 or f
        length = a.get("length", .5)
        L.update(osc=OSC_SWEEP, inc=[inc(f), inc(f0 - f), 0, 0, 0, 0], g=[4096, 0], tau_t=us(dec),
                 tau_sw=us(k) if f0 != f else 0)
        if a.get("noise"):
            L.update(seed=11, ng=round(a["noise"] * 4096), nenv=NE_EXP, tau_n=us(a.get("ndec", 40)))
    elif block == "sweep":
        f0, f1, k, dec, sq = a.get("f0", 2600), a.get("f1", 180), a.get("k", 90), a.get("dec", 25), a.get("sq", False)
        length = a.get("length", .08)
        L.update(osc=OSC_SWEEP, inc=[inc(f1), inc(f0 - f1), 0, 0, 0, 0], g=[round((.6 if sq else 1) * 4096), 0],
                 sq=1 if sq else 0, tau_t=us(dec), tau_sw=us(k) if f0 != f1 else 0)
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
    elif block == "brush":
        tmix = a.get("tmix", .2)
        length = a.get("length", .3)
        L.update(osc=OSC_TWO, inc=[inc(a.get("tf", 210)), 0, 0, 0, 0, 0], g=[round(tmix * 4096), 0], tau_t=us(30),
                 seed=71, ng=round((1 - tmix) * 1.5 * 4096), nenv=NE_CONST,
                 filt=[("lp", a.get("lp", 5500), .7), ("hp", 400, .7)], post=PE_ATT,
                 att=round(a.get("att", .004) * SR), tau_p=us(a.get("dec", 9)))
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
    elif block == "click":
        dec = a.get("dec", 300)
        length = a.get("length", .02)
        L.update(seed=61, ng=round(a.get("noise", .3) * 4096), nenv=NE_EXP, tau_n=us(dec), imp=1,
                 filt=[("hp", a.get("hp", 4000), .7)], post=PE_EXP, tau_p=us(dec * .6))
    elif block == "crackle":
        length = a.get("length", .45)
        L.update(seed=97, ng=4096, nenv=NE_CRACKLE, dens=round(a.get("density", 180) / SR * 2 ** 32), tau_n=us(4),
                 filt=[("lp", a.get("lp", 7000), .7)], post=PE_EXP, tau_p=us(3))
    elif block == "partials":
        lst, length = a["lst"], a["length"]
        assert len(lst) <= 7 and all(len(p) == 3 or (j == 0 and p[3]) for j, p in enumerate(lst)), "partials: up to 7, the first may sweep"
        L.update(osc=OSC_PART, np=len(lst), inc=[inc(p[0]) for p in lst],
                 pa=[round(p[1] * 4096) for p in lst] + [0] * (7 - len(lst)), ptau=[us(p[2]) for p in lst] + [0] * (7 - len(lst)))
        if len(lst[0]) > 3:                              # the first swept from f0 down to f: its phase 2 pi f(t) t, as kits.js
            L.update(psw=1, pspan=inc(lst[0][3] - lst[0][0]), tau_sw=us(lst[0][4] if len(lst[0]) > 4 and lst[0][4] else 30))
        if a.get("att"):
            L["swell"] = round(a["att"] * SR)
        if a.get("noise"):
            L.update(seed=101, ng=round(a["noise"] * 4096), nenv=NE_CONST, post=PE_EXP, tau_p=us(a.get("ndec", 40)),
                     filt=[("bp", a["nbp"], a.get("nq", 1))] if a.get("nbp") else [])
    elif block == "cymbal":                              # partials (and the ping) over a bank of noise bands, high-passed
        fr, dec, length = a["fr"], a["dec"], a["length"]
        ping, bps = a.get("ping", 0), a.get("bps", (7500, 10000, 12500))
        n = len(fr)
        L.update(osc=OSC_PART, np=n + (1 if ping else 0), inc=[inc(f) for f in fr] + ([inc(ping)] if ping else []),
                 pa=[round(.9 / n * 4096)] * n + ([round(.3 * 4096)] if ping else []),
                 ptau=[us(dec * (1 + j * .12)) for j in range(n)] + ([us(25)] if ping else []),
                 poff=[round(j * 1.7 / (2 * math.pi) * 2 ** 32) & 0xFFFFFFFF for j in range(n)] + [0] * (8 - n),
                 seed=113, ng=round(a.get("noise", .6) * 4096), nenv=NE_EXP, tau_n=us(dec), nbank=len(bps),
                 bank=[("bp", b, 3) for b in bps], fall=1, filt=[("hp", a.get("hp", 5000), .7)])
        L["pa"] += [0] * (7 - len(L["pa"]))
        L["ptau"] += [0] * (7 - len(L["ptau"]))
    elif block == "scrape":
        length, fr = a.get("length", 1.3), a.get("fr", (1870, 2930, 4410, 6120))
        n = math.floor(SR * length)
        L.update(osc=OSC_SCRAPE, inc=[inc(f) for f in fr] + [0, 0], g=[round(.8 / len(fr) * 4096), len(fr)],
                 poff=[round(j / (2 * math.pi) * 2 ** 32) & 0xFFFFFFFF for j in range(len(fr))],
                 seed=131, seed2=lcg_after(131, n), ng=round(a.get("noise", .5) * 4096), nenv=NE_CONST,
                 filt=[("bp", a.get("bp", 3200), 4), ("hp", 1200, .7)], post=PE_SCRAPE, att=round(.05 * SR),
                 tau_p=us(2.2))
    else:
        raise SystemExit(f"gen_kv_tables: no block {block}")
    L["n"] = L["nout"] = math.floor(SR * length)
    L["filt"] = [gen_sk_tables.svf(*f) for f in L["filt"]]
    L["bank"] = [gen_sk_tables.svf(*f) for f in L["bank"]]
    L["inc"] = (L["inc"] + [0] * 8)[:8]
    return L


def wrapped(rec):
    """one layer, with its crush, stutter and room (kits.js wraps them around a drum function)"""
    if rec[0] == "crush":
        L = wrapped(rec[1])
        L["crsh"], L["crst"] = 15 - rec[2], round(max(1, SR / rec[3]) * 65536)
        return L
    if rec[0] == "stutter":
        L = wrapped(rec[1])
        n, gate, gap = rec[2].get("n", 3), rec[2].get("gate", .012), rec[2].get("gap", .018)
        assert gap >= gate and n <= 3
        L.update(stn=n, stgate=min(first_at(gate), L["n"]), st9=first_at(gate * .9),
                 stoff=[math.floor(k * gap * SR) for k in range(n)] + [0] * (3 - n),
                 stg=[round((1 - k * .18) * 4096) for k in range(n)] + [0] * (3 - n), nout=math.floor(SR * (n * gap + gate)))
        return L
    if rec[0] == "drive":                                # kits.js drive: tanh(v amt) / tanh(amt)
        L = wrapped(rec[1])
        assert not L["drive"] and not L["crsh"] and not L["stn"] and not L["room"], "drive: first, once"
        L["drive"], L["dinv"] = round(rec[2] * 4096), round(4096 / math.tanh(rec[2]))
        return L
    if rec[0] == "room":
        L = wrapped(rec[1])
        r = rec[2]
        L.update(room=1, rlp=gen_sk_tables.svf("lp", r.get("lp", 5000), .7), rmix=round(r.get("mix", .18) * 4096),
                 nout=L["nout"] + math.floor(SR * .09))
        return L
    return layer(rec[0], rec[1])


def drum(rec):
    """the layers and their gains"""
    if rec[0] == "mix":
        return [wrapped(rec[1]), wrapped(rec[2])], [4096, round(rec[3] * 4096)]
    return [wrapped(rec)], [4096]


def main():
    out = Path(sys.argv[1])
    L = ["/* generated by tools/gen_kv_tables.py from the prototype's kits (tools/kits_ref.py KIT_DEFS): do not edit */",
         "#ifndef KV_TABLES_H", "#define KV_TABLES_H",
         f"#define KV_NKIT {len(KITS)}", "#define KV_TAPS 6", ""]
    layers, drums, names, abbr = [], [], [], []
    for kit in KITS:
        row = []
        for lane, (peak, rec) in enumerate(kits_ref.KIT_DEFS[kit]):
            ls, gs = drum(rec)
            raw = kits_ref.render(rec)
            n = len(raw)
            assert n == max(l["nout"] for l in ls), (kit, lane, n, [l["nout"] for l in ls])
            p = max(abs(v) for v in raw)
            row.append(dict(layer=len(layers), nl=len(ls), lg=gs + [0] * (2 - len(gs)), n=n,
                            fade=min(n, math.floor(n * .02) + 8), gain=round(peak / p * HEADROOM * 2 * 4096)))
            layers += ls
        drums.append(row)
        names.append([NAME5[s] for s in SHORT[kit]])
        abbr.append(SHORT[kit])
    xdrums = []                                          # Hyperlands (Dec 15): each kit's six signature hits, SK-ONE last
    for kit in kits_ref.EXTRA_KITS:
        row = []
        for name, ab, peak, rec in kits_ref.EXTRA_DEFS[kit]:
            ls, gs = drum(rec)
            raw = kits_ref.render(rec)
            n = len(raw)
            assert n == max(l["nout"] for l in ls), (kit, name, n, [l["nout"] for l in ls])
            p = max(abs(v) for v in raw)
            row.append(dict(layer=len(layers), nl=len(ls), lg=gs + [0] * (2 - len(gs)), n=n,
                            fade=min(n, math.floor(n * .02) + 8), gain=round(peak / p * HEADROOM * 2 * 4096)))
            layers += ls
        xdrums.append(row)
    for row in drums + xdrums:
        for d in row:
            assert d["gain"] < 32768 and d["n"] < 2 ** 32, d
    L.append("typedef struct { uint8_t kind; int16_t a1, a2, a3, k; } kv_filt_t;")
    # Packed (Dec 22: 63 KB of rows, 85 % zeros, became ~30; Dec 29: ~14): a row holds only what differs from layer to
    # layer. The settings that go together (few combinations of them exist) are shared rows it points to by number, and
    # so are the filters, the arrays and the times. Read in place: nothing is unpacked, a drum costs no more
    L.append("""typedef struct { uint32_t pspan, dens; uint16_t swell, gate, gfade; int16_t rmix, glvl; } kv_rp_t;
typedef struct { uint32_t crst; uint16_t att; uint8_t rlp, bursts, fb[3]; } kv_rq_t;      /* (rlp, fb: KV_FILT) */
typedef struct { uint32_t tau_tail, seed2; uint16_t t0, stgate, st9, ramp, bstart[4], stoff[3]; int16_t stg[3], tlvl; } kv_rs_t;
typedef struct { uint8_t p, q, s; } kv_rare_t;            /* what few layers have (KV_RP KV_RQ KV_RS): row 0, none of it */
typedef struct { int16_t g[2], drive, dinv; uint16_t poff; uint8_t fall, sq, imp, room, np, ninc; } kv_la_t;   /* (poff: where its list starts in KV_U) */
typedef struct { uint16_t tau_n; uint8_t osc, nenv, post, crsh, seed, f1; } kv_lb_t;      /* (tau_n, tau_sw, tau_t, tau_p, n, nout: where each is in KV_U) */
typedef struct { uint16_t tau_sw, tau_t; int16_t ng; uint8_t psw, nbank, nf, stn; } kv_lc_t;
typedef struct { uint16_t n, nout; } kv_ld_t;
typedef struct {
    uint16_t inc, ptau, pa, tau_p;                       /* inc ptau: where each list starts in KV_U; pa: in KV_PA */
    uint8_t x, f0, a, b, c, d;                           /* x: KV_RARE; f0, kv_lb_t f1: its filters, KV_FILT; a b c d: KV_LA .. KV_LD */
} kv_layer_t;
typedef struct { uint32_t n; uint16_t fade; } kv_dn_t;
typedef struct { int16_t lg[2]; uint8_t nl; } kv_dl_t;
typedef struct { uint16_t layer; int16_t gain; uint8_t n, l; } kv_drum_t;                 /* n: KV_DN; l: KV_DL */""")
    filts, rares, pool, pas = [(0, 0, 0, 0, 0)], [], [], []

    def once(lst, v):
        if v not in lst:
            lst.append(v)
        return lst.index(v)

    def run(lst, xs):
        """where xs stands in lst (added at its end if nowhere yet)"""
        xs = list(xs)
        for i in range(len(lst) - len(xs) + 1):
            if lst[i:i + len(xs)] == xs:
                return i
        lst.extend(xs)
        return len(lst) - len(xs)

    def rare(l):
        return (tuple(l[k] for k in ("swell", "ramp", "gate", "gfade", "t0", "att", "stgate", "st9", "glvl", "tlvl", "rmix")),
                tuple(l["stg"]), tuple(l["bstart"]), tuple(l["stoff"]), (l["bursts"], once(filts, tuple(l["rlp"]))),
                tuple(once(filts, tuple(f)) for f in (l["bank"] + [(0, 0, 0, 0, 0)] * 3)[:3]),
                tuple(l[k] for k in ("seed2", "tau_tail", "crst", "dens", "pspan")))
    rp, rq, rs, la, lb, lc, ld, dn, dl = ([] for _ in range(9))      # the shared rows

    def rare_row(r):
        (swell, ramp, gate, gfade, t0, att, stgate, st9, glvl, tlvl, rmix), stg, bst, sto, (bursts, rlp), fb, z = r
        seed2, tau_tail, crst, dens, pspan = z
        return (once(rp, (pspan, dens, swell, gate, gfade, rmix, glvl)), once(rq, (crst, att, rlp, bursts, fb)),
                once(rs, (tau_tail, seed2, t0, stgate, st9, ramp, bst, sto, stg, tlvl)))
    once(rares, rare_row(rare(new_layer())))
    rows = []
    for l in layers:
        ninc = max([j + 1 for j, v in enumerate(l["inc"]) if v] or [0])
        npoff = l["np"] if l["osc"] == OSC_PART else 4 if l["osc"] == OSC_SCRAPE else 0
        assert l["seed"] < 256 and len(l["bank"]) <= 3 and len(l["filt"]) <= 2 and l["np"] <= 7
        f = [once(filts, tuple(x)) for x in l["filt"]] + [0] * (2 - len(l["filt"]))
        x = once(rares, rare_row(rare(l)))
        u = {k: run(pool, [l[k]]) for k in ("n", "nout", "tau_t", "tau_sw", "tau_n", "tau_p")}
        inc, ptau = run(pool, l["inc"][:ninc]), run(pool, l["ptau"][:l["np"]])
        poff, pa = run(pool, l["poff"][:npoff]), run(pas, l["pa"][:l["np"]])
        rows.append((inc, ptau, pa, u["tau_p"], x, f[0],
                     once(la, (tuple(l["g"]), l["drive"], l["dinv"], poff, l["fall"], l["sq"], l["imp"], l["room"], l["np"], ninc)),
                     once(lb, (u["tau_n"], l["osc"], l["nenv"], l["post"], l["crsh"], l["seed"], f[1])),
                     once(lc, (u["tau_sw"], u["tau_t"], l["ng"], l["psw"], l["nbank"], len(l["filt"]), l["stn"])),
                     once(ld, (u["n"], u["nout"]))))
    assert len(pool) < 65536

    def wrap(xs, u=""):
        return "\n".join("    " + ", ".join(f"{v}{u}" for v in xs[i:i + 12]) + "," for i in range(0, len(xs), 12))
    L.append(f"static const kv_filt_t KV_FILT[{len(filts)}] = {{")
    L += ["    {%d, %d, %d, %d, %d}," % x for x in filts]
    L.append("};")

    def c(v):
        return "{" + ", ".join(map(c, v)) + "}" if isinstance(v, (tuple, list)) else f"{v}u" if v > 0x7FFFFFFF else str(v)

    def table(typ, name, xs, most=256):
        assert len(xs) <= most, (name, len(xs))          # (its rows are pointed to by a byte)
        L.append(f"static const {typ} {name}[{len(xs)}] = {{")
        L.extend("    " + c(x) + "," for x in xs)
        L.append("};")
    assert len(filts) <= 256
    for typ, name, xs in (("kv_rp_t", "KV_RP", rp), ("kv_rq_t", "KV_RQ", rq), ("kv_rs_t", "KV_RS", rs), ("kv_rare_t", "KV_RARE", rares)):
        table(typ, name, xs)
    L.append(f"static const uint32_t KV_U[{len(pool)}] = {{\n" + wrap(pool, "u") + "\n};")
    L.append(f"static const int16_t KV_PA[{max(1, len(pas))}] = {{\n" + wrap(pas or [0]) + "\n};")
    for typ, name, xs in (("kv_la_t", "KV_LA", la), ("kv_lb_t", "KV_LB", lb), ("kv_lc_t", "KV_LC", lc), ("kv_ld_t", "KV_LD", ld)):
        table(typ, name, xs)
    table("kv_layer_t", "KV_LAYER", rows, 65536)

    def drum_row(d):
        return (d["layer"], d["gain"], once(dn, (d["n"], d["fade"])), once(dl, (tuple(d["lg"]), d["nl"])))
    d1, d2 = ([[drum_row(d) for d in row] for row in k] for k in (drums, xdrums))
    table("kv_dn_t", "KV_DN", dn)
    table("kv_dl_t", "KV_DL", dl)
    L.append(f"#define KV_NX {len(xdrums[0])}")
    for name, k, nm in (("KV_DRUM[KV_NKIT][8]", d1, KITS), (f"KV_XDRUM[{len(xdrums)}][KV_NX]", d2, kits_ref.EXTRA_KITS)):
        L.append(f"static const kv_drum_t {name} = {{" + ("   /* the signature hits: the kits' order, SK-ONE last */" if k is d2 else ""))
        L.extend(f"    {c(row)},   /* {n} */" for n, row in zip(nm, k))
        L.append("};")
    L.append(f"static const char *const KV_XNAME[{len(xdrums)}][KV_NX] = {{" + ", ".join(
        "{" + ", ".join(f'"{e[0]}"' for e in kits_ref.EXTRA_DEFS[k]) + "}" for k in kits_ref.EXTRA_KITS) + "};")
    L.append(f"static const char *const KV_XABBR[{len(xdrums)}][KV_NX] = {{" + ", ".join(
        "{" + ", ".join(f'"{e[1]}"' for e in kits_ref.EXTRA_DEFS[k]) + "}" for k in kits_ref.EXTRA_KITS) + "};")
    taps = [[.007, .5], [.013, .38], [.021, .3], [.034, .22], [.047, .16], [.063, .1]]
    L.append("static const uint16_t KV_TAP_N[KV_TAPS] = {" + ", ".join(str(math.floor(t * SR)) for t, _ in taps) + "};")
    L.append("static const int16_t KV_TAP_G[KV_TAPS] = {" + ", ".join(str(round(g * 4096)) for _, g in taps) + "};")
    L.append(f"#define KV_ROOMN {math.floor(.063 * SR) + 1}")
    L.append("static const char *const KV_NAME[KV_NKIT][8] = {" + ", ".join(
        "{" + ", ".join(f'"{s}"' for s in r) + "}" for r in names) + "};")
    L.append("static const char *const KV_ABBR[KV_NKIT][8] = {" + ", ".join(
        "{" + ", ".join(f'"{s}"' for s in r) + "}" for r in abbr) + "};")
    L.append("#endif")
    out.write_text("\n".join(L) + "\n")
    print(f"kv tables: {len(KITS)} kits, {len(layers)} layers -> {out}")


if __name__ == "__main__":
    main()
