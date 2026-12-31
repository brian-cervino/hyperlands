#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The picture a shared link shows (Reddit, Discord, messages): 1200 x 630, social.png in the style's media folder.
Its words and its screen (a square picture of the firmware's own HOME, in the style's folder) are site.json's "card"; the tags that name the
picture: web/make_site.py social().

  STYLE=x python3 tools/make_social.py            (needs Pillow)"""
import json
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
import style

ROOT = Path(__file__).resolve().parent.parent
FONT = ROOT / "assets" / "fonts" / "InterTight[wght].ttf"
W, H, K = 1200, 630, 2                                        # drawn at twice the size
BG = (6, 7, 12)
LINES = [((168, 108, 255), [(0, 508), (130, 470), (300, 502), (470, 438), (640, 500), (800, 452), (980, 508), (1200, 462)]),
         ((72, 170, 255), [(0, 536), (180, 508), (350, 540), (520, 494), (700, 540), (860, 500), (1040, 540), (1200, 512)]),
         ((58, 230, 140), [(0, 566), (210, 546), (400, 572), (570, 540), (740, 574), (930, 544), (1090, 570), (1200, 556)]),
         ((255, 158, 66), [(0, 594), (240, 582), (430, 600), (620, 578), (810, 600), (1000, 584), (1200, 596)])]


def font(px, wt):
    f = ImageFont.truetype(str(FONT), round(px * K))
    f.set_variation_by_axes([wt])
    return f


def spaced(d, x, y, s, f, fill, gap):
    for c in s:
        d.text((x, y), c, font=f, fill=fill, anchor="ls")
        x += d.textlength(c, font=f) + gap * K


def main():
    st = json.loads(style.path("site.json").read_text(encoding="utf-8"))
    card = st.get("card")
    if not card:
        raise SystemExit(f'site.json of {style.name()} has no "card": {{"screen", "top", "lines"}} (styles/hyperlands has one)')
    im = Image.new("RGB", (W * K, H * K), BG)
    ink = Image.new("RGB", im.size)                           # the four layers' lines, with a glow
    d = ImageDraw.Draw(ink)
    for c, p in LINES:
        d.line([(x * K, y * K) for x, y in p], fill=c, width=3 * K, joint="curve")
    for r, a in ((26, .9), (7, .6)):
        im = ImageChops.add(im, ink.filter(ImageFilter.GaussianBlur(r * K)).point(lambda v: int(v * a)))
    im = ImageChops.lighter(im, ink)
    s, bx, by, pad = 404, 736, 92, 16                         # the FM-1's screen
    shot = Image.open(style.own(card["screen"])).convert("RGB").resize((s * K, s * K), Image.LANCZOS)
    halo = Image.new("RGB", im.size)
    halo.paste(shot, (bx * K, by * K))
    im = ImageChops.add(im, halo.filter(ImageFilter.GaussianBlur(46 * K)).point(lambda v: int(v * .8)))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([(bx - pad) * K, (by - pad) * K, (bx + s + pad) * K, (by + s + pad) * K], 24 * K, fill=(16, 17, 24),
                        outline=(62, 65, 82), width=2 * K)
    im.paste(shot, (bx * K, by * K))
    x = 64
    spaced(d, x * K, 176 * K, card["top"], font(22, 650), (158, 165, 190), .8)
    size = 92
    while d.textlength(st["brand"], font=font(size, 800)) > 612 * K:      # (a long name: smaller, clear of the screen)
        size -= 2
    d.text(((x - 4) * K, 274 * K), st["brand"], font=font(size, 800), fill=(243, 243, 248), anchor="ls")
    for i, t in enumerate(card["lines"]):                     # two at most; the last in the accent
        d.text((x * K, (346 + 46 * i) * K), t, font=font(38, 560), fill=(255, 158, 66) if i and i == len(card["lines"]) - 1 else (214, 218, 232), anchor="ls")
    o = ROOT / st["media"] / "social.png"
    im.resize((W, H), Image.LANCZOS).save(o, optimize=True)
    print(o, o.stat().st_size)


if __name__ == "__main__":
    main()
