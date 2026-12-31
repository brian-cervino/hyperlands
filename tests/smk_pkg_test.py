#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The SMK-37's package: laid out for that keyboard and no other, and what is inside is this build.

    python3 tests/smk_pkg_test.py build/smk37[-elite] [the maker's own package, from outside the repository]

With the maker's package the table of the memory's parts is compared with its own, byte for byte.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import fm1pkg_make as P  # noqa: E402

AREA, SLOT = 0x9D000, 0x97FBC
PROTECTED = ((0x0, 0x4000), (0xC0000, 0xC2000), (0xF4000, 0xFE000), (0xFF000, 0x100000))
bad = 0


def ok(good, what):
    global bad
    bad += not good
    print(f"{'ok  ' if good else 'FAIL'} {what}")


def logical(raw, marks):
    return b"".join(raw[i * 48:i * 48 + 47] for i in range(marks)) + raw[marks * 48:]


def files(img):
    h = bytearray(img[:0x40])
    P.enc(h, 0, 0x40)
    out = {}
    for i in range(struct.unpack_from("<H", h, 8)[0]):
        e = bytearray(img[0x40 + i * 0x50:0x90 + i * 0x50])
        P.enc(e, 0, 0x50)
        typ, _, crc, _, off, size, _ = struct.unpack_from("<HHHHIII", e, 0)
        name = bytes(e[0x40:0x50]).split(b"\0")[0].decode()
        out[name] = (typ, crc, img[off:off + size])
    return out


def marks_of(raw):
    """20, or the 36 of the maker's SMK-37 packages: the count with which the memory image's checksum is right"""
    for n in (20, 36):
        _, crc, body = files(logical(raw, n))["flash.bin"]
        if P.crc16(body) == crc:
            return n
    raise SystemExit("not a whole package")


def main():
    d = Path(sys.argv[1])
    pk = sorted(d.glob("*.fwsc"), key=lambda p: -p.stat().st_mtime)      # the last one built
    ok(bool(pk), f"a package: {pk[0].name if pk else 'none'}")
    raw = pk[0].read_bytes()
    ident = "".join(chr((raw[i * 48 + 47] - i - 1) & 0xFF) for i in range(20) if raw[i * 48 + 47] != 0x7D)
    model, other = ("SMK-37 Elite", "SMK-37 Pro") if d.name.endswith("-elite") else ("SMK-37 Pro", "SMK-37 Elite")
    ok(ident.startswith(model + "_") and ident[len(model) + 1:].isdigit() and len(ident) <= 20, f"it says which keyboard it is for: {ident}")
    f = files(logical(raw, marks_of(raw)))
    ok(set(f) == {"flash.bin", "ota.bin"}, "two parts: the memory image and the update loader")
    fl = f["flash.bin"][2]
    ok(all(P.crc16(x[2]) == x[1] for x in f.values()), "both parts' checksums")
    ok(len(fl) == AREA, "the image is the app area, to 0x9D000: nothing above it is in the package")
    head = bytearray(fl[0x4000:])
    P.sfc(head, 0, len(head), 0, P.KEY)
    app = (d / "felucca.bin").read_bytes()
    ok(len(app) <= SLOT and bytes(head[0x120:0x120 + len(app)]) == app, f"the app inside is this build's ({len(app)} B of {SLOT})")
    ok(struct.unpack_from("<I", head, 8)[0] >= 0x120 + SLOT, "the app's place is this keyboard's")
    want = b"".join(P.entry(0xFFFF, *r) for r in P.BOARDS["smk37"][2])
    ok(bytes(head[0x60:0x60 + len(want)]) == want, "the table of the memory's parts")
    table = fl[0x4060:0x4120]                            # (as it is stored: with the chip's key)
    ldr = (d / "loader" / "loader.bin").read_bytes()
    ok(f"ota-{model}_900".encode() in ldr and other.encode() not in ldr and b"ota-FM-1" not in ldr, f"the loader says {model}, and nothing else")
    ok(f["ota.bin"][2] == (d / "loader" / "ota.bin").read_bytes(), "the loader inside is this build's")
    ok(ident.encode() in app and other.encode() not in app and b"FM-1_9" not in app, f"the app says {model}, and nothing else")
    ll = (d / "felucca.ll").read_text(errors="replace")   # (the record's name is written a byte at a time: not a string in the app)
    ok(f"ota-{model}_016" in ll and f"ota-{other}" not in ll, f"the update's record names {model}")
    for lo, hi in PROTECTED[1:]:
        ok(lo >= AREA, f"{lo:#07x}..{hi - 1:#07x} is outside the image")
    if len(sys.argv) > 2:
        r = Path(sys.argv[2]).read_bytes()
        m = files(logical(r, marks_of(r)))["flash.bin"][2]
        ok(len(m) == AREA, "the maker's image has the same size")
        ok(m[0x4060:0x4120] == table, "the maker's table of the memory's parts is the same, byte for byte")
    print("SMK-37 package: " + ("FAILED" if bad else "passed"))
    return bad != 0


sys.exit(main())
