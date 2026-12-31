#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""PRESETS as the firmware has it (style_test.c, LIST=1) against the style's library.py: every sound in its own bank, in order.
Then against styles/STYLE/sounds/places.txt, if the style has one: a song keeps a sound's engine and place, so a sound that has
been out once stays where it was, and new ones come last.

  STYLE=NAME python3 tests/style_places.py LIST [--write]     --write: a release's places kept (new ones are added)"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import style  # noqa: E402
from library import LIBRARY  # noqa: E402

rows = [l.split("\t") for l in Path(sys.argv[1]).read_text(encoding="utf-8").splitlines()]
want = [(b, s[2] if isinstance(s, tuple) else s) for b, l in LIBRARY for s in l]
bad = [f"{w[1]}: {w[0]} in library.py, the firmware has {r[3]} in {r[0]}" for w, r in zip(want, rows) if w != (r[0], r[3])]
bad += [f"{len(want)} sounds in library.py, {len(rows)} in PRESETS"] if len(want) != len(rows) else []
now = {(r[1], r[2]): r[3] for r in rows}
f = style.own("sounds", "places.txt")
kept = [l.split("\t") for l in f.read_text(encoding="utf-8").splitlines() if l[:1].isdigit()] if f.exists() else []
bad += [f"engine {e} place {p}: {n} before, {now.get((e, p), 'nothing')} now" for e, p, n in kept if now.get((e, p)) != n]
if bad:
    print("FAIL  the sounds' places:\n  " + "\n  ".join(bad[:12]))
    sys.exit(1)
if "--write" in sys.argv:
    f.write_text("# engine, place, name: what songs refer to (tests/style_places.py). Never change a line\n"
                 + "".join(f"{e}\t{p}\t{n}\n" for (e, p), n in sorted(now.items(), key=lambda x: (int(x[0][0]), int(x[0][1])))), encoding="utf-8")
print(f"{len(rows)} sounds, each in its bank; {len(kept)} places as they were")
