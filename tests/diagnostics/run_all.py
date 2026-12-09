#!/usr/bin/env python3
"""Run every host diagnostic in this folder and report pass / fail / known stale.

    python3 tests/diagnostics/run_all.py      (or: make diag)

Exit 1 when a diagnostic fails that is not listed in KNOWN_STALE, or when a listed one
passes (take it off the list). Nothing here needs an emulator, a rom or a rig.

KNOWN_STALE: a diagnostic of live code that is known broken and why, so it is listed and
not hidden. Empty since 2026-11-17; keep it that way.
"""
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).parent
KNOWN_STALE = {}


def main():
    tests = sorted(p for p in HERE.glob('check_*.py'))
    passed, failed, stale, revived = [], [], [], []
    for t in tests:
        ok = subprocess.run([sys.executable, str(t)], capture_output=True, text=True).returncode == 0
        if t.name in KNOWN_STALE:
            (revived if ok else stale).append(t.name)
        else:
            (passed if ok else failed).append(t.name)
    print('diagnostics: %d pass, %d fail, %d known stale' % (len(passed), len(failed), len(stale)))
    for n in failed:
        print('  FAIL   %s' % n)
    for n in stale:
        print('  stale  %-44s %s' % (n, KNOWN_STALE[n]))
    for n in revived:
        print('  PASSES NOW, remove from KNOWN_STALE: %s' % n)
    sys.exit(1 if failed or revived else 0)


if __name__ == '__main__':
    main()
