#!/usr/bin/env python3
"""Exercise the actual prepared-packet component with scalar color and bounds checks."""
from pathlib import Path
import os
import subprocess
import tempfile
with tempfile.TemporaryDirectory(prefix='sprite-prepare-') as tmp:
    exe = str(Path(tmp) / 'check')
    subprocess.run([os.environ.get('CC', 'clang'), '-std=c99', '-O1', '-g',
                    '-fsanitize=address,undefined',
                    '-DR60_SP_SMALL_WORDS=256u', '-DR60_SP_SMALL_HEIGHT=24u',   # the line's split (mk/line.mk R60SPRPREP2S/H); the header no longer defaults it
                    str(Path(__file__).with_suffix('.c')), '-o', exe], check=True)
    subprocess.run([exe], check=True)
