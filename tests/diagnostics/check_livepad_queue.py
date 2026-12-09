#!/usr/bin/env python3
"""Compile and exercise the controller press queue with sanitizers."""
from pathlib import Path
import os
import subprocess
import tempfile

with tempfile.TemporaryDirectory(prefix='livepad-queue-') as tmp:
    exe = str(Path(tmp) / 'check')
    subprocess.run([os.environ.get('CC', 'clang'), '-std=c99', '-O1', '-g',
                    '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined',
                    str(Path(__file__).with_suffix('.c')), '-o', exe], check=True)
    subprocess.run([exe], check=True)
