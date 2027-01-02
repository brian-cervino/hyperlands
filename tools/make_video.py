#!/usr/bin/env python3
"""Hyperlands (Dec 18): the overview video, from a performance recorded through the firmware (tests/zz_video.c).

  build/host/zz_video build/video              -> audio.wav, screen.rgb (240x240 RGB, 30 fps), events.tsv
  python3 tools/make_video.py build/video OUT.mp4   (numpy, Pillow, ffmpeg; the hl-video Docker image has them)

The look is the Field Guide's: the dark field, the four layer-coloured ridge lines (here moved by the music), the
FM-1's real screen, and Inter Tight set large, cut on the beat. No cards, no labels over headings.
"""
import math, subprocess, sys, wave
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT = ROOT / "assets" / "fonts" / "InterTight[wght].ttf"
W, H, FPS = 1920, 1080, 30
BG = (6, 7, 12)
TX = (236, 236, 243)
MUT = (154, 158, 182)
VI, BL, GR, OR = (160, 100, 255), (60, 168, 255), (46, 230, 127), (255, 150, 46)
URL = "brian-cervino.github.io/hyperlands"
OPEN = (0.10, 0.40, 5.5)                                 # the first picture shows the screen as it is at 5.5 s, gone by 0.4 s

_fonts = {}


def font(size, weight=800):
    k = (size, weight)
    if k not in _fonts:
        f = ImageFont.truetype(str(FONT), size)
        try:
            f.set_variation_by_axes([weight])
        except Exception:
            pass
        _fonts[k] = f
    return _fonts[k]


def ease(x):
    x = min(max(x, 0.0), 1.0)
    return 1 - (1 - x) ** 3


# ---------------------------------------------------------------- the recording
def load(d):
    d = Path(d)
    ev = {}
    for line in (d / "events.tsv").read_text().splitlines():
        t, name = line.split("\t")
        ev.setdefault(name, float(t))
    with wave.open(str(d / "audio.wav")) as w:
        fs = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).astype(np.float32) / 32768
    raw = np.memmap(d / "screen.rgb", np.uint8, "r").reshape(-1, 240, 240, 3)
    return ev, fs, x, raw


def envelopes(x, fs, n):
    """per video frame: kick (30-120 Hz), bass (120-400), mid (400-2k), high (2k-8k), each 0..1, fast up, slow down"""
    mono = x.mean(1)
    hop = fs / FPS
    win = int(fs * 0.05)
    bands = [(30, 120), (120, 400), (400, 2000), (2000, 8000)]
    out = np.zeros((n, 4), np.float32)
    f = np.fft.rfftfreq(win, 1 / fs)
    hann = np.hanning(win)
    for i in range(n):
        a = int(i * hop)
        seg = mono[a:a + win]
        if len(seg) < win:
            seg = np.pad(seg, (0, win - len(seg)))
        sp = np.abs(np.fft.rfft(seg * hann)) ** 2
        for j, (lo, hi) in enumerate(bands):
            out[i, j] = sp[(f >= lo) & (f < hi)].sum()
    out = np.log10(out + 1e-9)
    for j in range(4):                                   # 0..1 over this band's range in the piece
        lo, hi = np.percentile(out[:, j], 5), np.percentile(out[:, j], 99.5)
        out[:, j] = np.clip((out[:, j] - lo) / (hi - lo + 1e-9), 0, 1)
    sm = np.zeros_like(out)                              # fast attack, slow release
    for i in range(n):
        p = sm[i - 1] if i else out[0]
        sm[i] = np.where(out[i] > p, out[i], p * 0.82 + out[i] * 0.18)
    return sm


# ---------------------------------------------------------------- the words: (in, out, [(in, text, size, colour)])
def cues(ev):
    P, B = ev["play_at"], ev["bar_len"]
    b = lambda n: P + n * B
    return [
        (0.0, b(4), [(-1.0, "FM-1 firmware", 104, TX), (-1.0, "built for", 104, TX),     # (there from the first picture,
                     (-1.0, "industrial, EBM,", 104, TX), (-1.0, "and synthpop.", 104, OR)]),   # which is the thumbnail)
        (b(4), b(6), [(b(4), "Program", 112, TX), (b(4) + B / 2, "the drums.", 112, GR)]),
        (b(6), b(8), [(b(6), "Or start from", 84, MUT), (b(6) + B / 4, "a genre-inspired", 84, MUT),
                      (b(6) + B / 4, "pattern.", 84, MUT)]),
        (b(8), b(10), [(b(8), "200", 260, OR), (b(8) + B / 2, "sounds for dark", 84, TX),
                       (b(8) + B / 2, "electronic music.", 84, TX)]),
        (b(12), b(14), [(b(12), "Bring your music", 112, TX), (b(12) + B / 2, "to life.", 112, BL)]),
        (b(14) - 0.12, b(18), [(ev["bend"], "15 circuit", 112, TX), (ev["bend"], "bends.", 112, VI),
                               (b(14), "Stutter.", 72, MUT), (b(15), "Reverse.", 72, MUT), (b(16), "Bit rot.", 72, MUT),
                               (b(17), "Shuffle.", 72, MUT)]),
        (b(18), b(22), [(b(18), "Play it live.", 112, TX), (ev["mutes"], "Mute.", 96, OR), (ev["sweep"], "Sweep.", 96, BL),
                        (ev["fill"], "Fill.", 96, GR)]),
        (b(22), b(24), [(b(22), "Build songs", 112, TX), (b(22) + B / 2, "from sections.", 112, VI)]),
        (b(24), b(28), [(b(24), "Arrange them.", 112, TX), (b(26), "Chain them", 112, TX), (b(26), "into a set.", 112, VI)]),
        (b(28), b(30), [(b(28), "Install it from", 84, TX), (b(28), "your browser.", 84, TX), (b(28) + B / 2, URL, 52, OR, 52)]),
        (ev["song_play"] + 6 * B, ev["stop"], [(ev["song_play"] + 6 * B, "Welcome to", 112, TX),
                                               (ev["song_play"] + 6 * B + B / 2, "Hyperlands.", 112, OR)]),
    ]


def draw_words(img, t, cs, box, maxw=840):
    """the cue whose span holds t: its lines so far, stacked; the whole block (every line, shown or not yet) fitted to
    maxw and centred by its ink on the box's middle (the screen's centre line); each line slides up as it lands"""
    x0, ymid = box
    for t0, t1, lines in cs:
        if not (t0 <= t < t1):
            continue
        if not any(l[0] <= t for l in lines):
            return
        d = ImageDraw.Draw(img)
        wt = lambda size: 800 if size >= 84 else 600
        widest = max(font(l[2], wt(l[2])).getlength(l[1]) for l in lines)
        k = min(1.0, maxw / widest)
        rows, y = [], 0.0
        for l in lines:
            size = max(12, int(l[2] * k))
            y += (l[4] if len(l) > 4 else 0) * k
            f = font(size, wt(l[2]))
            bb = f.getbbox(l[1])
            rows.append((l, f, y, y + bb[1], y + bb[3]))
            y += size * 1.06
        top, bot = min(r[3] for r in rows), max(r[4] for r in rows)
        oy = ymid - (top + bot) / 2
        for (tin, text, size, col, *_), f, yy, _a, _b in rows:
            if tin <= t:
                e = ease((t - tin) / 0.18)
                c = tuple(int(BG[i] + (col[i] - BG[i]) * min(1, e * 1.4)) for i in range(3))
                d.text((x0, oy + yy + (1 - e) * 22), text, font=f, fill=c)
        return


# ---------------------------------------------------------------- the ridges: the Field Guide's four lines, moving
RIDGE = [[0, 70, 90, 48, 170, 62, 260, 30, 340, 55, 430, 22, 520, 50, 610, 34, 700, 58, 800, 40],
         [0, 78, 110, 60, 200, 72, 300, 46, 390, 66, 480, 42, 570, 64, 660, 50, 740, 70, 800, 58],
         [0, 84, 120, 72, 230, 80, 320, 64, 420, 78, 510, 62, 600, 76, 700, 66, 800, 76],
         [0, 89, 140, 82, 260, 88, 360, 78, 460, 86, 560, 80, 660, 87, 800, 82]]
RCOL = [VI, BL, GR, OR]
RBAND = [3, 2, 1, 0]                                     # violet: highs, blue: mids, green: bass, orange: kick
_rng = np.random.default_rng(7)
RJIT = [_rng.uniform(0.4, 1.0, 64) for _ in range(4)]


def ridge_pts(j, t, e, reveal, top, height):
    p = RIDGE[j]
    xs = np.array(p[0::2], float)[:-1] / 800             # (the tile without its last point: it wraps onto the next
    ys = np.array(p[1::2], float)[:-1] / 90              # tile's first, so the line runs on with no seam)
    shift = (t * (0.010 + 0.004 * j)) % 1.0              # drifting left, as the worlds' cameras do
    pts = []
    for rep in (-1, 0, 1, 2):
        for i, (a, c) in enumerate(zip(xs, ys)):
            u = a + rep - shift
            if -0.3 <= u <= 1.3 and u <= (reveal + 0.02 if reveal < 1 else 9):
                lift = e[RBAND[j]] * RJIT[j][(i + rep * 17) % 64] * 0.55
                yy = c - lift * (1 - c) * 2.2
                pts.append((u * W, top + yy * height))
    pts.sort()
    return pts


def draw_ridges(base, glow, t, e, reveal, top=760, height=300, spike=0.0):
    d = ImageDraw.Draw(base)
    g = ImageDraw.Draw(glow)
    for j in range(4):
        ee = e.copy()
        ee[RBAND[j]] = min(1.0, ee[RBAND[j]] + spike)
        pts = ridge_pts(j, t, ee, reveal, top, height)
        if len(pts) > 1:
            d.line(pts, fill=RCOL[j], width=3, joint="curve")
            g.line([(x / 4, y / 4) for x, y in pts], fill=RCOL[j], width=3)


# ---------------------------------------------------------------- the screen
def layout(t, ev):
    """screen (x, y, size, alpha) for time t: beside the words, gone for the name, centred and big for the drop"""
    P, B = ev["play_at"], ev["bar_len"]
    split = (1060, 150, 780, 1.0)
    gone = (1060, 150, 780, 0.0)
    big = (480, 80, 920, 1.0)
    keys = [(0.0, split), (P + 10 * B - 0.01, split), (P + 10 * B, gone), (P + 11 * B - 0.01, gone),
            (P + 11 * B, big), (P + 12 * B - 0.3, big), (P + 12 * B, split), (ev["stop"] - 0.4, split), (ev["stop"], gone),
            (1e9, gone)]
    for (ta, a), (tb, b) in zip(keys, keys[1:]):
        if ta <= t < tb:
            k = ease((t - ta) / max(1e-3, min(0.35, tb - ta))) if a != b else 1.0
            if a[3] != b[3] and tb - ta < 0.05:
                k = 1.0
            return tuple(a[i] + (b[i] - a[i]) * k for i in range(4)), a == b
    return keys[-1][1], True


def paste_screen(img, glow, scr, lay, kick):
    x, y, s, al = lay
    if al <= 0.01:
        return
    s2 = int(s * (1 + 0.010 * kick))
    x -= (s2 - s) / 2
    y -= (s2 - s) / 2
    big = scr.resize((s2, s2), Image.LANCZOS)
    bez = 18
    d = ImageDraw.Draw(img)
    fill = tuple(int(BG[i] + ((20, 21, 30)[i] - BG[i]) * al) for i in range(3))
    edge = tuple(int(BG[i] + ((56, 58, 74)[i] - BG[i]) * al) for i in range(3))
    d.rounded_rectangle((x - bez, y - bez, x + s2 + bez, y + s2 + bez), 26, fill=fill, outline=edge, width=2)
    if al < 1:
        big = Image.blend(Image.new("RGB", big.size, fill), big, al)
    img.paste(big, (int(x), int(y)))
    tiny = scr.resize((20, 20), Image.BILINEAR).resize((s2 // 4, s2 // 4), Image.BILINEAR)   # the screen's light
    k = (0.55 + 0.45 * kick) * al
    glow.paste(Image.blend(Image.new("RGB", tiny.size, (0, 0, 0)), tiny, k), (int(x / 4), int(y / 4)))


# ---------------------------------------------------------------- whole frames
def wordmark(img, glow, t, t0, cx, cy, width, sub=None):
    k = ease((t - t0) / 0.25)
    f = font(10, 800)
    size = 10
    while True:                                          # the size that fills the width
        f = font(size, 800)
        if f.getlength("HYPERLANDS") > width:
            f = font(size - 4, 800)
            break
        size += 4
    tw = f.getlength("HYPERLANDS")
    c = tuple(int(BG[i] + (TX[i] - BG[i]) * k) for i in range(3))
    ImageDraw.Draw(img).text((cx - tw / 2, cy - size * 0.62), "HYPERLANDS", font=f, fill=c)
    ImageDraw.Draw(glow).text(((cx - tw / 2) / 4, (cy - size * 0.62) / 4), "HYPERLANDS", font=font(max(8, size // 4), 800),
                              fill=tuple(int(v * 0.35 * k) for v in TX))
    return size


def frame_at(i, ev, env, raw, cs):
    t = i / FPS
    P, B = ev["play_at"], ev["bar_len"]
    e = env[i]
    img = Image.new("RGB", (W, H), BG)
    glow = Image.new("RGB", (W // 4, H // 4), (0, 0, 0))
    fi = i
    if "song_view" in ev and ev["song"] <= t < ev["song_view"]:   # (SEQ held: the song view it opens, not the page under it)
        fi = int(ev["song_view"] * FPS) + 1
    scr = Image.fromarray(np.array(raw[min(fi, len(raw) - 1)]))
    end0 = ev["stop"]
    reveal = 1.0                                         # (the lines are whole from the first picture)
    drop = P + 10 * B
    slam = max(0.0, 1 - (t - drop) / 0.6) if t >= drop else 0.0
    if t < OPEN[1]:                                      # the opening: the screen with the riff on it, then the empty page
        k = ease((t - OPEN[0]) / (OPEN[1] - OPEN[0]))
        j = int(OPEN[2] * FPS)
        scr = Image.blend(Image.fromarray(np.array(raw[j])), scr, k)
        e = env[j] + (e - env[j]) * k
    draw_ridges(img, glow, t, e, reveal, spike=slam * 0.8)
    lay, _ = layout(t, ev)
    paste_screen(img, glow, scr, lay, e[0])
    if drop <= t < drop + B:                             # the drop: the name, full width
        wordmark(img, glow, t, drop, W / 2, 470, 1640)
    elif t >= end0:                                      # the end: the name, what it is, where to get it
        wordmark(img, glow, t, end0, W / 2, 400, 1300)
        d = ImageDraw.Draw(img)
        for tin, text, size, col, wt, y in ((end0 + 0.5, "Free firmware for the M-VAVE FM-1", 46, MUT, 600, 560),
                                            (end0 + 1.1, URL, 58, OR, 700, 640)):
            k = ease((t - tin) / 0.3)
            if k > 0:
                f = font(size, wt)
                c = tuple(int(BG[j] + (col[j] - BG[j]) * k) for j in range(3))
                d.text((W / 2 - f.getlength(text) / 2, y), text, font=f, fill=c)
    else:
        draw_words(img, t, cs, (120, 540) if lay[3] > 0.5 or t < 1 else (W / 2 - 700, 540))
    g = glow.filter(ImageFilter.GaussianBlur(10)).resize((W, H), Image.BILINEAR)
    out = np.minimum(np.asarray(img, np.uint16) + (np.asarray(g, np.uint16) * 3) // 2, 255).astype(np.uint8)
    last = len(raw) / FPS
    fade = min(1.0, (last - t) / 0.8)                   # out to black (never in from black: a preview would be a black box)
    if fade < 1:
        out = (out.astype(np.float32) * max(0.0, fade)).astype(np.uint8)
    return out


def main():
    src, mp4 = Path(sys.argv[1]), sys.argv[2]
    ev, fs, x, raw = load(src)
    n = len(raw)
    if len(sys.argv) > 3:                                # stills: make_video.py DIR OUTDIR --stills t1,t2,..
        Path(mp4).mkdir(parents=True, exist_ok=True)
        env = envelopes(x, fs, n)
        for t in (float(v) for v in sys.argv[4].split(",")):
            Image.fromarray(frame_at(int(t * FPS), ev, env, raw, cues(ev))).save(f"{mp4}/still_{t:05.1f}.jpg", quality=88)
        return
    env = envelopes(x, fs, n)
    cs = cues(ev)
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}",
                           "-r", str(FPS), "-i", "-", "-i", str(src / "audio.wav"),
                           "-af", f"loudnorm=I=-14:TP=-1.5:LRA=11,alimiter=limit=0.84:level=false,afade=t=out:st={n / FPS - 0.8:.2f}:d=0.8",
                           "-c:v", "libx264", "-preset", "slow", "-crf", "17", "-pix_fmt", "yuv420p", "-tune", "animation",
                           "-c:a", "aac", "-b:a", "256k", "-ar", "48000", "-shortest", "-movflags", "+faststart", mp4],
                          stdin=subprocess.PIPE)
    for i in range(n):
        ff.stdin.write(frame_at(i, ev, env, raw, cs).tobytes())
        if i % 300 == 0:
            print(f"  {i}/{n}", flush=True)
    ff.stdin.close()
    ff.wait()
    print(f"video: {mp4} ({n / FPS:.1f} s)")


if __name__ == "__main__":
    main()
