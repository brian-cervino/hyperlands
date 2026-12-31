"""The style being built: its data lives in styles/<STYLE>/, STYLE from the environment, hyperlands by
default. Tools read a style's files through here, so one checkout builds any style.

A style holds only what is its own. A file it lacks comes from the style its site.json names as "base" (style.h includes
the base's style.h in the same way). Tools write with own(): never into the base."""
import importlib.util
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def name():
    return os.environ.get("STYLE") or "hyperlands"


def own(*parts):
    """the style's own place for a file (its folder made), there or not: what a tool writes"""
    d = ROOT / "styles" / name()
    if not d.is_dir():
        raise SystemExit(f"style {name()!r}: no folder {d}")
    p = d.joinpath(*parts)
    p.parent.mkdir(parents=True, exist_ok=True)
    return p


def path(*parts):
    """a file of the style, or of its base: path("library_gain.json")"""
    p = first = own(*parts)
    seen, st = set(), name()
    while not p.exists() and st not in seen:
        seen.add(st)
        site = ROOT / "styles" / st / "site.json"
        st = json.loads(site.read_text(encoding="utf-8")).get("base") if site.exists() else None
        if not st:
            return first
        p = ROOT.joinpath("styles", st, *parts)
    return p if p.exists() else first


def load(module):
    """a Python file of the style as a module: load("library").LIBRARY"""
    spec = importlib.util.spec_from_file_location(f"style_{name()}_{module}", path(module + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def mark():
    """the style's mark on the songs and sounds it stores (style.h STYLE_MARK, its first letter lowest): "OWS" """
    import re
    m = re.search(r"^#define STYLE_MARK 0x([0-9A-Fa-f]{6})u", path("style.h").read_text(encoding="utf-8"), re.M)
    s = bytes.fromhex(m.group(1))[::-1].decode("ascii") if m else ""
    if not re.fullmatch("[A-Z0-9]{3}", s):
        raise SystemExit(f"style {name()!r}: style.h needs its own STYLE_MARK, three capitals or digits (core.h OWN_MAGIC)")
    return s


def colours():
    """the screen's colours for BASS DRUMS PAD LEAD TEXTURE KEYS (style.h STYLE_COLOURS), as a page writes them"""
    import re
    st, m = name(), None
    while st and not m:                              # (a style that sets none has its base's)
        d = ROOT / "styles" / st
        m = re.search(r"^#define STYLE_COLOURS \\\n((?:.*\\\n)*.*)", (d / "style.h").read_text(encoding="utf-8"), re.M)
        st = json.loads((d / "site.json").read_text(encoding="utf-8")).get("base")
    return ["#" + "".join(f"{int(v, 16):02x}" for v in c) for c in re.findall(r"OW_RGB\(0x(\w+), 0x(\w+), 0x(\w+)\)", m.group(1))]


def cflags():
    """the compiler's flag for the style's style.h (none for hyperlands: core.h's default)"""
    return [] if name() == "hyperlands" else [f'-DSTYLE_H="../../styles/{name()}/style.h"']
