#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Make the site (GitHub Pages):

  index.html                  redirect to the installer (the old URL keeps working)
  firmware/felucca-VER.fwsc   the package (+ LICENSE, LICENSING.md, LICENSES/: the package holds
                              JieLi SDK files under Apache-2.0, see LICENSING.md)
  webapp/installer/index.html index_pkg.html, self-contained (fm1pkg.js, fm1ota.js, metadata inlined)
  webapp/editor/index.html    editor/index.html, self-contained (the same code, and the firmware's own list of settings:
                              web/editor/sim.c, compiled here with cc; needs build/gen)
  webapp/sequencer/           sequencer/index.html, the same way, with its player (worklet.js) and the firmware it plays
                              (seq.wasm: web/sequencer/build.sh; without that file the page is left out)
  releases/index.html         every version's notes (releases.html, from RELEASE_NOTES.md)
  guide/                      the style's own manual, if it has one (styles/<STYLE>/guide/index.html and its PDF)
  src/                        not touched

  web/make_site.py build/felucca-X.Y.fwsc X.Y OUT_DIR

The package must be one made by tools/fm1pkg_make.py (Felucca's own loader, no vendor files).
Its identity (the style's number, site.json; a plain build: FM-1_900) is read from the package; the device must report it after
the install.
"""
import hashlib
import html as htmllib
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SHIP_EDITOR = False   # Felucca's own editor (web/editor.html) stays out: it describes Felucca's engines. Hyperlands' is web/editor/
BLOCKS, BLK, KEEP = 20, 0x30, 0x2F


def strip_module(src):
    src = re.sub(r"^export\s+", "", src, flags=re.M)
    return re.sub(r"^import .*?;\n", "", src, flags=re.M)


def product_of(raw):
    """the package identity: one marker byte after each of the first 20 blocks (fm1pkg.js productOf)"""
    return "".join(chr((m - i - 1) & 0xFF) for i in range(BLOCKS) if (m := raw[i * BLK + KEEP]) != 0x7D)


sys.path.insert(0, str(HERE.parent / "tools"))
import style      # noqa: E402  (the style built, styles/<STYLE>/)
import site_bar   # noqa: E402
ST = json.loads(style.path("site.json").read_text(encoding="utf-8"))
ST["mark"] = style.mark()
ST.setdefault("scenes", "worlds")   # (what HOME shows)
ST.setdefault("tagline", "")     # (under the install page's title; none: no line)
# the pages' colours for BASS DRUMS PAD LEAD TEXTURE KEYS: site.json's "layers", or the screen's own (style.h STYLE_COLOURS)
ST["layers"] = json.dumps(ST.get("layers") or style.colours())
SITE = ST["site_url"]                                    # a shared link's picture needs the full address
SOCIAL = {                                               # what a shared link shows (Reddit, Discord, messages): a page's title
    # and text; site.json's "social" has the style's own for any of them (the home page's at least)
    "": ("{{name}}: firmware for the M-VAVE FM-1", "Free, open-source firmware for the M-VAVE FM-1. Install it from your browser."),
    "webapp/installer/": ("Install {{name}} on your FM-1",
         "Install or update from Chrome or Edge over USB, and back up your songs and sounds. You can go back to the official firmware any time."),
    "webapp/sequencer/": ("{{name}} sequencer: write songs in your browser",
         "A whole song on one screen, played with the firmware's own sounds. Try it without an FM-1, then save to your FM-1, a file or MIDI."),
    "webapp/editor/": ("{{name}} sound editor for the FM-1",
         "Every setting of a sound on one screen, changing on your FM-1 as you listen. Keeps your sounds and setlist in order too."),
    "webapp/emu/": ("Play {{name}} in your browser",
         "The same firmware the FM-1 runs, with its sounds, sequencer, songs and worlds. No FM-1 needed."),
    "guide/": ("{{name}} Field Guide",
         "How to use {{name}} on the M-VAVE FM-1, from a three-step quick start to every page and control."),
    "releases/": ("What's new in {{name}}", "Every version's release notes."),
}
ST.setdefault("after_href", "../editor/")      # (Dec 28) after an install: where the card's button goes, and its words (a key of installer_text.js)
ST.setdefault("after_text", "edGo")
SOCIAL.update({k: tuple(v) for k, v in ST.get("social", {}).items()})


def fill(html):
    """the style's words: {{key}} from site.json, {{file:x}} the style's web/x"""
    html = re.sub(r"\{\{file:([^}]+)\}\}", lambda m: style.path("web", m.group(1)).read_text(encoding="utf-8"), html)
    if "//example.com" in ST["source_url"]:                # (Dec 28) no address for the source yet: no paragraph that links to it
        html = re.sub(r"\n[ \t]*<p>(?:(?!</p>)[^\n])*\{\{source_url\}\}(?:(?!</p>)[^\n])*</p>", "", html)
    return english(re.sub(r"\{\{(\w+)\}\}", lambda m: ST[m.group(1)], html))


def english(html):
    """(Dec 28) site.json "english_only": the pages always open in English, without the button to Japanese (the words stay)"""
    if not ST.get("english_only") or 'id="lang"' not in html:
        return html
    html, n = re.subn(r"^let lang = \(navigator\.language.*$", 'let lang = "en";', html, flags=re.M)
    html, k = re.subn(r'<p [^>]*>(<button[^>]*id="lang"[^>]*></button>)</p>|(<button) (id="lang")',
                      lambda m: f'<p style="display:none">{m[1]}</p>' if m[1] else f"{m[2]} hidden {m[3]}", html)
    if (n, k) != (1, 1):
        raise SystemExit("make_site.py: english_only: the page's language line or button has changed")
    return html


def lib(*names):
    """the pages' shared code, one module"""
    return "\n".join(strip_module((HERE / n).read_text(encoding="utf-8")) for n in names)


def editor_data(root):
    """the editor's controls, value texts and sound list, printed by the firmware's own code (web/editor/sim.c)"""
    exe = root / "build" / "editor" / "layout"
    exe.parent.mkdir(parents=True, exist_ok=True)
    inc = [f"-I{root / d}" for d in ("build/gen", "firmware/src", "firmware/hal", "firmware/bsp/chip", "firmware/bsp/boards/fm1")]
    subprocess.run(["cc", "-O1", "-w", "-std=gnu99", "-ffp-contract=off", "-DSIM_LAYOUT", "-DFM1SK_UI=1", "-DFM1SK_SONG=1", *style.cflags(), *inc,
                    "-o", str(exe), str(HERE / "editor" / "sim.c"), "-lm"], check=True)
    out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout
    json.loads(out)
    return out.strip().replace("<", "\\u003c")


def notes_html(text):
    """RELEASE_NOTES.md's own few forms: ## headings, lists, paragraphs, **bold** and links."""
    def line(x):
        x = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", htmllib.escape(x.strip()))
        parts = re.split(r"(\[[^\]]+\]\([^)]+\))", x)
        for i, q in enumerate(parts):
            m = re.fullmatch(r"\[([^\]]+)\]\(([^)]+)\)", q)
            if m:
                url = m[2] if m[2].startswith("https://") else ST["source_url"].rstrip("/") + "/blob/main/" + m[2]
                parts[i] = f'<a href="{url}">{m[1]}</a>'
            else:
                parts[i] = re.sub(re.escape(ST["site_url"].split("://")[1]) + r"[\w/]*", r'<a href="https://\g<0>">\g<0></a>', q)
        return "".join(parts)
    out = []
    for block in re.split(r"\n\s*\n", text.strip()):
        rows = [r for r in block.split("\n") if r.strip()]
        while rows and rows[0].startswith("#"):
            out.append(f"<h3>{line(rows.pop(0).lstrip('#'))}</h3>")
        if rows and rows[0].startswith("- "):
            items = re.split(r"^- ", "\n".join(rows), flags=re.M)[1:]
            out.append("<ul>" + "".join(f"<li>{line(' '.join(x.split()))}</li>" for x in items) + "</ul>")
        elif rows:
            out.append(f"<p>{line(' '.join(rows))}</p>")
    return "".join(out)


def put_in(html, marks, name):
    for mark, text in marks.items():
        if html.count(mark) != 1:
            raise SystemExit(f"{name} must contain {mark} once; update make_site.py")
        html = html.replace(mark, text)
    return html


def social(out):
    """each page's title, description and picture for shared links (tools/make_social.py; none without it)"""
    pic = (out / "media" / "social.png").exists()
    esc = lambda x: htmllib.escape(x, quote=True)
    for path, (title, text) in SOCIAL.items():
        f = out / path / "index.html"
        if not f.exists():
            continue
        s, title, text = f.read_text(encoding="utf-8"), fill(title), fill(text)
        tags = [("property", "og:type", "website"), ("property", "og:site_name", ST["name"]), ("property", "og:url", SITE + path),
                ("property", "og:title", title), ("property", "og:description", text), ("name", "twitter:card", "summary_large_image" if pic else "summary")]
        if pic:
            tags += [("property", "og:image", SITE + "media/social.png"),
                ("property", "og:image:type", "image/png"), ("property", "og:image:width", "1200"), ("property", "og:image:height", "630"),
                ("property", "og:image:alt", f"{ST['name']}, free firmware for the M-VAVE FM-1, beside its home screen")]
        if '<meta name="description"' not in s:
            tags.insert(0, ("name", "description", text))
        if s.count("</title>") < 1 or "og:title" in s:
            raise SystemExit(f"{f}: one title, and no og: tags of its own; update make_site.py")
        s = s.replace("</title>", "</title>\n" + "\n".join(f'<meta {k}="{n}" content="{esc(v)}">' for k, n, v in tags), 1)
        f.write_text(s, encoding="utf-8")


def main(pkg, version, out):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_(9\d\d|\d{4})", product):
        raise SystemExit(f"{pkg}: identity {product!r} is not a package of ours (FM-1_9xx or FM-1_NNNN)")
    if b"FELUCCA-LOADER-1" not in raw:              # Felucca loader marker: never publish a package with vendor files
        raise SystemExit(f"{pkg}: no Felucca loader in it; the site ships only fm1pkg_make.py packages "
                         "(a package patched from an official one carries vendor files)")
    html = site_bar.stamp((HERE / "index_pkg.html").read_text(encoding="utf-8"), "../../")
    name = f"{ST['slug']}-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    # the release notes: the style's RELEASE_NOTES.md ("# NAME VERSION", then a list).
    # None yet: no page, and the installer shows no links to it
    notes = style.own("RELEASE_NOTES.md")       # (how many versions: with one, no link to past ones)
    past = len(re.findall(rf"^# {re.escape(ST['name'])} ", notes.read_text(encoding="utf-8"), flags=re.M)) if notes.exists() else 0
    meta = json.dumps({"version": version, "product": product, "pkg": "../../firmware/" + name, "notes": past})
    html = fill(put_in(html, {"/*LIB*/": lib("fm1pkg.js", "fm1ota.js", "fm1backup.js", "hllink.js"), "/*META*/": meta}, "index_pkg.html"))
    editor = fill(put_in(site_bar.stamp((HERE / "editor" / "index.html").read_text(encoding="utf-8"), "../../", "editor"),
                  {"/*LIB*/": lib("fm1backup.js", "hlsong.js", "hllink.js"), "/*DATA*/": editor_data(HERE.parent)}, "editor/index.html"))
    inst, ed, fw = out / "webapp" / "installer", out / "webapp" / "editor", out / "firmware"
    if ed.exists():
        shutil.rmtree(ed)                          # (what a site made before left there)
    for d in (inst, ed, fw):
        d.mkdir(parents=True, exist_ok=True)
    for old in [*fw.glob("felucca-*.fwsc"), *fw.glob(f"{ST['slug']}-*.fwsc")]:          # one package: the current one
        old.unlink()
    (inst / "index.html").write_text(html, encoding="utf-8")
    (ed / "index.html").write_text(editor, encoding="utf-8")
    shutil.copy(pkg, fw / name)
    lic = HERE.parent / "LICENSES"                  # the package holds JieLi SDK files (Apache-2.0): their
    (fw / "LICENSES").mkdir(exist_ok=True)          # licence travels next to it, with Felucca's own
    names = sorted(f.name for f in lic.glob("*.txt"))
    for n in names:
        shutil.copy(lic / n, fw / "LICENSES" / n)
    (fw / "LICENSES" / "index.html").write_text(    # the installer links this folder: Pages lists no folders
        '<!doctype html><meta charset="utf-8"><title>' + ST["name"] + ' licences</title><h1>Licence texts</h1><ul>'
        + "".join(f'<li><a href="{n}">{n}</a></li>' for n in names)
        + '</ul><p><a href="../LICENSING.md">LICENSING.md</a> · <a href="../LICENSE">LICENSE (GPL-3.0)</a></p>\n',
        encoding="utf-8")
    for doc in ("LICENSE", "LICENSING.md"):
        shutil.copy(HERE.parent / doc, fw / doc)
    emu = HERE.parent / "build" / "emu"                 # (Hyperlands, Dec 18: the browser emulator, web/emu/build.sh)
    if (emu / "felucca.wasm").exists():
        if (out / "webapp" / "emu").exists():
            shutil.rmtree(out / "webapp" / "emu")
        shutil.copytree(emu, out / "webapp" / "emu")
        page = out / "webapp" / "emu" / "index.html"     # (the style's words and bar)
        page.write_text(site_bar.stamp(fill(page.read_text(encoding="utf-8")), "../../", "emu"), encoding="utf-8")
    seq = HERE.parent / "build" / "sequencer" / "seq.wasm"   # (Dec 27: the song page, playing this style's firmware)
    if seq.exists():
        sq = out / "webapp" / "sequencer"
        sq.mkdir(parents=True, exist_ok=True)
        tag = hashlib.sha256(seq.read_bytes() + (HERE / "sequencer" / "worklet.js").read_bytes()).hexdigest()[:10]
        page = site_bar.stamp((HERE / "sequencer" / "index.html").read_text(encoding="utf-8"), "../../", "sequencer", flat=True)
        (sq / "index.html").write_text(fill(put_in(page, {"/*LIB*/": lib("fm1backup.js", "hlsong.js", "hlseq.js", "hllink.js"), "/*VER*/": tag},
                                                   "sequencer/index.html")), encoding="utf-8")
        shutil.copy(HERE / "sequencer" / "worklet.js", sq / "worklet.js")
        shutil.copy(seq, sq / "seq.wasm")
    if notes.exists():                                       # (Dec 27: every version's notes on one page, #1.1 one version)
        rel = [b.split("\n", 1) for b in re.split(rf"^# {re.escape(ST['name'])} ", notes.read_text(encoding="utf-8"), flags=re.M)[1:]]
        page = site_bar.stamp(fill((HERE / "releases.html").read_text(encoding="utf-8")), "../")
        page = page.replace("<!--VERSIONS-->", "".join(f'<a href="#{v}">{v}</a>' for v in (r[0].strip() for r in rel)))
        page = page.replace("<!--NOTES-->", "\n".join(
            f'<section id="{v.strip()}"><h2>{ST["name"]} {v.strip()}{"<small>Latest</small>" if i == 0 else ""}</h2>{notes_html(b)}</section>'
            for i, (v, b) in enumerate(rel)))
        (out / "releases").mkdir(parents=True, exist_ok=True)
        (out / "releases" / "index.html").write_text(page, encoding="utf-8")
    guide = style.own("guide")                               # (Dec 28: a style's own manual, made by its guide/make_guide.py)
    if (guide / "index.html").exists():
        (out / "guide").mkdir(parents=True, exist_ok=True)
        (out / "guide" / "index.html").write_text(site_bar.stamp((guide / "index.html").read_text(encoding="utf-8"), "../", "manual", flat=True), encoding="utf-8")
        for f in guide.glob("*.pdf"):
            shutil.copy(f, out / "guide" / f.name)
    land, media = style.own("web", "landing.html"), HERE.parent / ST["media"]
    if land.exists() and media.exists():          # (Hyperlands, Dec 18: the home page and its pictures, tools/make_media.py)
        (out / "index.html").write_text(site_bar.stamp(fill(land.read_text(encoding="utf-8")), ""), encoding="utf-8")
        (out / "media").mkdir(exist_ok=True)
        for f in media.iterdir():
            shutil.copy(f, out / "media" / f.name)
    else:
      (out / "index.html").write_text(
        '<!doctype html><meta charset="utf-8"><title>' + ST["name"] + '</title>'
        '<meta http-equiv="refresh" content="0; url=webapp/installer/">'
        '<a href="webapp/installer/">' + ST["name"] + ' installer</a>\n', encoding="utf-8")
    social(out)
    print(f"site: {out}: webapp/installer ({len(html)} B), webapp/editor ({len(editor)} B), firmware/{name} ({len(raw)} B, {product})")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
