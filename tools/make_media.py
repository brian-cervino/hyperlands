#!/usr/bin/env python3
"""Hyperlands (Dec 18): the README's and the site's pictures, made from the firmware's own screens.

  1. capture (in the build container): OW_SHOTS=build/shots build/host/ow_test   and
     build/host/zz_clips build/clips_site 6 9 16 25 24      (ETHER PULSAR CHROMA IRIS HALO)
  2. python3 tools/make_media.py                       -> docs/hyperlands/*.png, *.webp
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SHOTS, CLIPS = ROOT / "build" / "shots", ROOT / "build" / "clips_site"
OUT = ROOT / "docs" / "hyperlands"
FONT = ROOT / "assets" / "fonts" / "InterTight[wght].ttf"
BG = (6, 7, 12)
LAYER = [(160, 100, 255), (60, 168, 255), (46, 230, 127), (255, 150, 46)]   # the Field Guide's ridge lines

SCREENS = {                       # file name: the firmware screen
    "pattern": "ow_song", "sound": "ow_bank_box", "shape": "ow_nav_edit2", "notes": "ow_roll",
    "drums": "ow_grid", "arrange": "ow_song_arrange", "perform": "ow_song2_perform", "guide": "ow_guide_00",
    "home": "ow_home_play", "circuit": "ow_fxsetup",
    "write": "ow_roll_empty", "end": "ow_song2_arrange", "songplay": "ow_song_home", "length": "ow_song_long",   # (Dec 19: the pillars' proof points)
}
FROM_VIDEO = {"bend": 31.5, "sections": 44.3,       # (Dec 19) the video's steps, for How it works:
              "v-write": 6.97, "v-drums": 10.78, "v-pattern": 14.0, "v-sound": 17.26, "v-world": 22.21,
              "v-perform": 40.6, "v-arrange": 45.64}    # (Dec 19) screens from the overview's recording (tests/zz_video.c): seconds
WORLDS = ["ETHER", "PULSAR", "CHROMA", "IRIS", "HALO"]
FRAMES = 88
FRAME_MS = 90


def font(size, weight=800):
    f = ImageFont.truetype(str(FONT), size)
    try:
        f.set_variation_by_axes([weight])
    except Exception:
        pass
    return f


def up(im, k=2):
    return im.convert("RGB").resize((im.width * k, im.height * k), Image.NEAREST)


def frames(world):
    return [Image.open(CLIPS / f"{world}_{i:03d}.ppm").convert("RGB") for i in range(FRAMES)]


def save_anim(ims, path, q=78):
    ims[0].save(path, save_all=True, append_images=ims[1:], duration=FRAME_MS, loop=0, quality=q, method=6)


def ridges(d, w, y0, h):
    pts = [[0, 70, 90, 48, 170, 62, 260, 30, 340, 55, 430, 22, 520, 50, 610, 34, 700, 58, 800, 40],
           [0, 78, 110, 60, 200, 72, 300, 46, 390, 66, 480, 42, 570, 64, 660, 50, 740, 70, 800, 58],
           [0, 84, 120, 72, 230, 80, 320, 64, 420, 78, 510, 62, 600, 76, 700, 66, 800, 76],
           [0, 89, 140, 82, 260, 88, 360, 78, 460, 86, 560, 80, 660, 87, 800, 82]]
    for c, p in zip(LAYER, pts):
        xy = [(p[i] * w / 800, y0 + p[i + 1] * h / 90) for i in range(0, len(p), 2)]
        d.line(xy, fill=c, width=3, joint="curve")


def banner():
    W, H, S = 1280, 440, 300                                  # the screen at 1.25x in a bezel on the right
    base = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(base)
    ridges(d, W, H - 120, 110)
    d.text((64, 92), "FIRMWARE FOR THE M-VAVE FM-1", font=font(22, 600), fill=(150, 156, 178))
    d.text((58, 124), "HYPERLANDS", font=font(112, 800), fill=(240, 240, 246))
    d.text((64, 258), "Industrial, EBM and synthpop on the FM-1.", font=font(30, 500), fill=(205, 208, 222))
    bx, by = W - S - 92, 46
    d.rounded_rectangle((bx - 14, by - 14, bx + S + 14, by + S + 14), 18, fill=(18, 19, 26), outline=(52, 54, 66), width=2)
    out = []
    for f in frames("IRIS"):
        im = base.copy()
        im.paste(f.resize((S, S), Image.LANCZOS), (bx, by))
        out.append(im)
    save_anim(out, OUT / "banner.webp", 80)
    out[40].save(OUT / "banner.png")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for name, shot in SCREENS.items():
        up(Image.open(SHOTS / f"{shot}.ppm")).save(OUT / f"screen-{name}.png", optimize=True)
    vid = ROOT / "build" / "video" / "screen.rgb"
    if vid.exists():
        raw = vid.read_bytes()
        for name, t in FROM_VIDEO.items():
            f = int(t * 30) * 240 * 240 * 3
            up(Image.frombytes("RGB", (240, 240), raw[f:f + 240 * 240 * 3])).save(OUT / f"screen-{name}.png", optimize=True)
    if "--video-only" in __import__("sys").argv:
        return
    for w in WORLDS:
        save_anim(frames(w), OUT / f"world-{w.lower()}.webp", 85)
    banner()
    for p in sorted(OUT.iterdir()):
        print(f"{p.stat().st_size:>9}  {p.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
