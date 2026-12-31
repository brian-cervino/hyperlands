#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The SMK-37's install page (smk37.html) and its control map (smk37_map.html), a folder of their own beside the FM-1's site.

    STYLE=name python3 web/make_smk.py build/smk37/felucca-smk37-X.Y.fwsc [build/smk37-elite/felucca-smk37-elite-X.Y.fwsc] X.Y OUT_DIR
    STYLE=name python3 web/make_smk.py --pdf OUT_DIR      (the map as a PDF to print, into the style's folder: smk37/; needs Chrome)

OUT_DIR is the site's folder smk37/: the page's links lead to the site around it (../), its words and link previews are
site.json's "smk" and "social". A version with a "-" in it (1.1-smk13) is a test build: the page says so, and has no bar.

Only packages made by tools/fm1pkg_make.py for the SMK-37 Pro and Elite are taken, one each; the page holds their SHA-256
and their numbers, and gives a keyboard the one made for it (smk37.js).
"""
import hashlib
import json
import html as htmllib
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "tools"))
import site_bar   # noqa: E402
import style      # noqa: E402
from make_site import lib, product_of, put_in  # noqa: E402


def names(text, start):
    """The strings of a C list, from START to its end, in the source's order."""
    part = text[text.index(start) + len(start):]
    return re.findall(r'"([^"]*)"', re.split(r"\*/|;|\n\n|\n#", part, maxsplit=1)[0])


def look(st):
    """The pages' own colours (site.json "smk" "look"); without them, those in the page."""
    v = st["smk"].get("look")
    return ":root{" + ";".join(f"--{k}:{c}" for k, c in v.items()) + "}\n" if v else ""


def control_map(st, version, both):
    src = style.path("style.h").read_text(encoding="utf-8")
    drums = (HERE.parent / "firmware/src/eng_drum.c").read_text(encoding="utf-8")
    fx = names(re.sub(r"/\*.*?\*/", "", src, flags=re.S), "#define STYLE_EFFECT_NAMES")[1:17]     # (0: none)
    dr = [d.capitalize() for d in names(drums, "OW_DKEY_NAME[27] =")]
    title = re.search(r'#define STYLE_EFFECT_TITLE "([^"]+)"', src).group(1)
    if not 8 <= len(fx) <= 16 or len(dr) != 27:
        raise SystemExit(f"control map: {len(fx)} effects, {len(dr)} drums")
    page = (HERE / "smk37_map.html").read_text(encoding="utf-8")
    fx += [""] * (16 - len(fx))                          # (the pads past the last effect: dark)
    for k, v in {"effects": json.dumps(fx), "drums": json.dumps(dr), "effect_js": json.dumps(title), "effect": title,
                 "name": st["name"], "version": version, "models": "SMK-37 Pro and Elite" if both else "SMK-37 Pro", "pdf": f"{st['name']}-SMK-37-control-map.pdf", "pick": st["smk"].get("pick", title + " effect"),
                 "scene": st.get("scenes", "worlds").rstrip("s"), "tracks": json.dumps(st["smk"]["tracks"]),
                 "link": ": turn it on here and on the FM-1, and keep your songs in the same order on both. It travels over this cable to the FM-1's MIDI IN, not over USB"}.items():
        page = page.replace("{{" + k + "}}", v)
    return page.replace("/*LOOK*/", look(st))


def finish(page, st, path, test, picture):
    """the site's bar, and the title, text and picture a shared link shows (site.json "social"); a test build has neither"""
    if test:
        return page
    title, text = (x.replace("{{name}}", st["name"]) for x in st["social"][path])
    tags = [("name", "description", text), ("property", "og:type", "website"), ("property", "og:site_name", st["name"]),
            ("property", "og:url", st["site_url"] + path), ("property", "og:title", title), ("property", "og:description", text),
            ("name", "twitter:card", "summary_large_image" if picture else "summary")]
    if picture:
        tags += [("property", "og:image", st["site_url"] + "smk37/social.png"), ("property", "og:image:type", "image/png"),
                 ("property", "og:image:width", "1200"), ("property", "og:image:height", "630"),
                 ("property", "og:image:alt", f"{st['name']}, free firmware for the M-VAVE SMK-37, beside its home screen")]
    tags = "\n".join(f'<meta {k}="{n}" content="{htmllib.escape(v, quote=True)}">' for k, n, v in tags)
    page = site_bar.stamp(page.replace("</title>", "</title>\n" + tags, 1), "../", flat=True)
    bar = 'class="hlbar-cta" href="../webapp/installer/"'           # (the bar's button: this keyboard's install, not the FM-1's)
    if page.count(bar) != 1:
        raise SystemExit("make_smk.py: the bar's Install button has changed (tools/site_bar.py)")
    return page.replace(bar, 'class="hlbar-cta" href="./#install"')


def pdf(out):
    """the map on white paper, from the page in OUT"""
    to = style.own("smk37") / f"{style_json()['name']}-SMK-37-control-map.pdf"
    to.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        f = Path(d) / "map.html"
        f.write_text((Path(out) / "map.html").read_text(encoding="utf-8"), encoding="utf-8")
        subprocess.run(["/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "--headless=new", "--no-pdf-header-footer",
                        "--virtual-time-budget=8000", f"--user-data-dir={d}/chrome", f"--print-to-pdf={to}", f.as_uri()], check=True, capture_output=True)
    shutil.copy(to, Path(out) / to.name)
    print(to, to.stat().st_size)


def style_json():
    return json.loads(style.path("site.json").read_text(encoding="utf-8"))


def main(*args):
    *pkgs, version, out = args
    out = Path(out)
    st, test = style_json(), "-" in version
    numbers, meta, files = {st.get("number_smk37"): "", st.get("number_smk37_elite"): "-elite"}, [], {}
    for pkg in map(Path, pkgs):
        raw = pkg.read_bytes()
        product, sha = product_of(raw), hashlib.sha256(raw).hexdigest()
        if product not in numbers:
            raise SystemExit(f"{pkg}: identity {product!r} is not one of this style's numbers for the SMK-37 ({list(numbers)}), or given twice")
        if b"FELUCCA-LOADER-1" not in raw:
            raise SystemExit(f"{pkg}: not one of ours (no loader of this family in it)")
        name = f"{st['slug']}-smk37{numbers.pop(product)}-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}-{sha[:8]}.fwsc"
        meta.append({"product": product, "pkg": name, "sha256": sha})
        files[name] = pkg
    smk, own = st["smk"], style.own("smk37")
    html = put_in((HERE / "smk37.html").read_text(encoding="utf-8"),
                  {"/*LIB*/": lib("fm1pkg.js", "fm1ota.js", "smk37.js"), "/*META*/": json.dumps({"version": version, "packages": meta})}, "smk37.html")
    esc = lambda x: re.sub(r"\b(SMK|FM|M)-(37|1|VAVE)\b", "\\1\u2011\\2", htmllib.escape(x, quote=False))      # (these names never break at their hyphen)
    both = len(meta) > 1                                 # (the Pro's file alone: the page speaks of the Pro only)
    for k, v in {"models": "For the SMK-37 Pro and the SMK-37 Elite." if both else "For the SMK-37 Pro.",
                 "finds": " The page finds out whether you have a Pro or an Elite and sends the right version." if both else "",
                 "elite": " M-VAVE uses the same firmware for the Elite, so it should run there too. Have one? <a href=\"{{issues}}\" target=\"_blank\" rel=\"noopener\">Tell us how it goes</a>." if both else "", "only": "SMK-37 Pro and the SMK-37 Elite" if both else "SMK-37 Pro",
                 "new": f'<h2>New in this version</h2>\n  <p class="p">{esc(smk["new"])}</p>' if smk.get("new") else "",
                 "gets": '<h2>What you get</h2>\n  <div class="three">' + "".join(f"<div><h3>{esc(a)}</h3><p>{esc(b)}</p></div>" for a, b in smk["gets"]) + "</div>\n",
                 "tag": esc(smk["tag"]), "built": esc(smk["built"]), "test": ": test build" if test else "", "site": st["site_url"] if test else "../",
                 "manual": st["site_url"] + "guide/" if test else "../guide/",
                 "issues": st["source_url"] + "/issues",
                 "source": st.get("source_smk37", st["source_url"]), "source_label": st.get("source_smk37", st["source_url"]).split("//")[1], "pdf": f"{st['name']}-SMK-37-control-map.pdf", "name": st["name"]}.items():
        html = html.replace("{{" + k + "}}", v)
    if "{{" in html:
        raise SystemExit("smk37.html: a word is missing: " + html[html.index("{{"):][:40])
    html = html.replace("/*LOOK*/", look(st))
    out.mkdir(parents=True, exist_ok=True)
    for old in out.glob(f"{st['slug']}-smk37-*.fwsc"):
        old.unlink()
    for name, pkg in files.items():
        shutil.copy(pkg, out / name)
    picture = (own / "social.png").exists()
    (out / "index.html").write_text(finish(html, st, "smk37/", test, picture), encoding="utf-8")
    (out / "map.html").write_text(finish(control_map(st, version, both), st, "smk37/map.html", test, picture), encoding="utf-8")
    for f in own.glob("*.p[dn][fg]"):                    # (the map to print, the link preview's picture)
        shutil.copy(f, out / f.name)
    lic = HERE.parent / "LICENSES"                       # (they travel with the packages: JieLi's files are Apache-2.0)
    (out / "LICENSES").mkdir(exist_ok=True)
    texts = sorted(f.name for f in lic.glob("*.txt"))
    for n in texts:
        shutil.copy(lic / n, out / "LICENSES" / n)
    (out / "LICENSES" / "index.html").write_text(
        f'<!doctype html><meta charset="utf-8"><title>{st["name"]} licenses</title><h1>License texts</h1><ul>'
        + "".join(f'<li><a href="{n}">{n}</a></li>' for n in texts)
        + '</ul><p><a href="../LICENSING.md">LICENSING.md</a> · <a href="../LICENSE">LICENSE (GPL-3.0)</a></p>\n', encoding="utf-8")
    for doc in ("LICENSE", "LICENSING.md"):
        shutil.copy(HERE.parent / doc, out / doc)
    print(f"SMK-37 page: {out} ({', '.join(m['product'] + ' ' + m['pkg'] for m in meta)})")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--pdf":
        sys.exit(pdf(sys.argv[2]))
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    main(*sys.argv[1:])
