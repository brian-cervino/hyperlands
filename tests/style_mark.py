#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""the style's mark on the songs and sounds it stores (core.h OWN_MAGIC): there, and no other style's here."""
import os
import sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import style  # noqa: E402
me, seen = style.name(), {}
for d in sorted(p.name for p in (style.ROOT / "styles").iterdir() if (p / "style.h").exists()):
    os.environ["STYLE"] = d
    seen.setdefault(style.mark(), []).append(d)
mark, who = next((m, w) for m, w in seen.items() if me in w)
if len(who) > 1:
    sys.exit(f"FAIL  STYLE_MARK {mark!r} is used by {' and '.join(who)}: each firmware needs its own, or it opens the other's songs")
print("mark:", mark)
