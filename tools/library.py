"""The sound library of the style being built: styles/<STYLE>/library.py (tools/style.py). The banks, their sounds and
what each sound changes are described there."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import style  # noqa: E402

_m = style.load("library")
LIBRARY = _m.LIBRARY
ENGINES = getattr(_m, "ENGINES", {})      # the style's own engines: {code: engine number}
