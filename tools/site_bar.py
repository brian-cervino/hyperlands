#!/usr/bin/env python3
"""Hyperlands (Dec 19): one top bar for the site's
pages, written between <!--HLBAR--> and <!--/HLBAR--> in each (run again after changing it):

  python3 tools/site_bar.py [MANUAL_HTML]

  the home page, the emulator, the installer, the sequencer, the editor, the release notes: stamped by web/make_site.py as it builds the site (stamp)
  MANUAL_HTML             the manual (Field Guide), also published elsewhere: absolute links, not sticky
The name, the brand and the source link are the style's (styles/<STYLE>/site.json).
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import style  # noqa: E402

ST = json.loads(style.path("site.json").read_text(encoding="utf-8"))   # the style's name, site, source
SITE = ST["site_url"]

CSS = """<link rel="preconnect" href="https://fonts.googleapis.com"><link href="https://fonts.googleapis.com/css2?family=Inter+Tight:wght@600;700;800&display=swap" rel="stylesheet">
<style>
.hlbar{position:sticky;top:0;z-index:50;background:rgba(6,7,12,.92);-webkit-backdrop-filter:blur(10px);backdrop-filter:blur(10px);border-bottom:1px solid #24263a;font-family:"Inter Tight",Inter,system-ui,-apple-system,sans-serif;color:#ececf3}
.hlbar.flat{position:relative}
.hlbar-in{max-width:1120px;margin:0 auto;padding:0 24px;min-height:60px;display:flex;align-items:center;gap:22px}
.hlbar a{text-decoration:none;color:inherit}
.hlbar-brand{font-weight:800;letter-spacing:.08em;font-size:15px;margin-right:auto}
.hlbar nav{display:flex;gap:22px}
.hlbar nav a{font-size:14px;font-weight:600;color:#9a9eb6;white-space:nowrap}
.hlbar nav a:hover,.hlbar nav a[aria-current]{color:#ececf3}
.hlbar-cta{font-size:14px;font-weight:700;background:#ececf3;color:#06070c!important;padding:8px 16px;border-radius:10px;white-space:nowrap}
@media (max-width:760px){.hlbar-in{flex-wrap:wrap;gap:0 16px;padding:10px 16px 0}.hlbar nav{order:3;width:100%;overflow-x:auto;gap:20px;padding:10px 0 12px;scrollbar-width:none}.hlbar nav::-webkit-scrollbar{display:none}}
@media print{.hlbar{display:none}}
</style>"""


def bar(base, current=None, flat=False):
    def a(href, label, key):
        cur = ' aria-current="page"' if key == current else ""
        return f'<a href="{href}"{cur}>{label}</a>'
    top, word = ST.get("bar", ["video", "Watch"])            # the home page's first stop: its part and its word (site.json)
    nav = "".join([a(f"{base}#{top}", word, "watch"), a(base + "#how", "How it works", "how"),
                   a(base + "webapp/emu/", "Emulator", "emu"), a(base + "guide/", "Manual", "manual"),
                   a(base + "webapp/sequencer/", "Sequencer", "sequencer"), a(base + "webapp/editor/", "Editor", "editor"),
                   a(ST["source_url"], "Source", "src") if "//example.com" not in ST["source_url"] else ""])   # (none until it has an address)
    return (f'<!--HLBAR-->{CSS}\n<header class="hlbar{" flat" if flat else ""}"><div class="hlbar-in">'
            f'<a class="hlbar-brand" href="{base or "./"}">{ST["brand"]}</a><nav aria-label="{ST["name"]}">{nav}</nav>'
            f'<a class="hlbar-cta" href="{base}webapp/installer/">Install</a></div></header><!--/HLBAR-->')


def put(path, html):
    s = path.read_text(encoding="utf-8")
    n = len(re.findall(r"<!--HLBAR-->.*?<!--/HLBAR-->", s, re.S))
    if n != 1:
        raise SystemExit(f"{path}: needs one <!--HLBAR--><!--/HLBAR--> (found {n})")
    path.write_text(re.sub(r"<!--HLBAR-->.*?<!--/HLBAR-->", lambda _: html, s, flags=re.S), encoding="utf-8")
    print(f"site_bar: {path}")


def stamp(html, base, current=None, flat=False):
    """the bar into a page's <!--HLBAR--><!--/HLBAR--> (web/make_site.py, as it builds the site)"""
    return re.sub(r"<!--HLBAR-->.*?<!--/HLBAR-->", lambda _: bar(base, current, flat), html, count=1, flags=re.S)


def main():
    """the manual, published apart from the site's pages (web/make_site.py stamps those as it builds them)"""
    if len(sys.argv) > 1:
        put(Path(sys.argv[1]), bar(SITE, "manual", flat=True))


if __name__ == "__main__":
    main()
