"""The blank style's kits: three of Hyperlands', to show a style can have any number (12 at most, and SK-ONE). A new
style writes its own KIT_DEFS (each kit's eight drums) and EXTRA_DEFS (its signature hits); hyperlands/kits.py has the
format."""
import importlib.util
from pathlib import Path

_s = importlib.util.spec_from_file_location("hyperlands_kits", Path(__file__).resolve().parent.parent / "hyperlands" / "kits.py")
_h = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_h)

EXTRA_KITS = ["ANALOG 80", "ELECTRO 09", "ACOUSTIC", "SK-ONE"]      # the order (style.h STYLE_KIT_IDS), SK-ONE last
KIT_DEFS = {k: _h.KIT_DEFS[k] for k in EXTRA_KITS if k in _h.KIT_DEFS}
EXTRA_DEFS = {k: _h.EXTRA_DEFS[k] for k in EXTRA_KITS}
PIECES = {k: v for k, v in _h.PIECES.items() if k in EXTRA_KITS} if set(_h.PIECES) <= set(_h.EXTRA_KITS) else _h.PIECES
CHECK = {k: v for k, v in _h.CHECK.items() if k in KIT_DEFS}
