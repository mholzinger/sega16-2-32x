"""A C source as one text: the file with every local `#include "x.inc"` expanded in place.

r60_main.c and md_main.c were split into included pieces; the diagnostics that slice a
function out of the source by its text read the whole unit through this.
"""
import re
from pathlib import Path


def expanded(path, _seen=None):
    path = Path(path)
    seen = _seen if _seen is not None else set()
    seen.add(path.resolve())

    def piece(m):
        for base in (path.parent, path.parent.parent, path.parent / 'r60'):
            inc = base / m.group(1)
            if inc.exists() and inc.resolve() not in seen:
                return expanded(inc, seen)
        return m.group(0)
    return re.sub(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+\.inc)"[^\n]*$', piece, path.read_text(), flags=re.M)
