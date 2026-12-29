#!/usr/bin/env python3
"""Exercise the rig's POSIX sh resolver against a temporary mount table."""
import os
from pathlib import Path
import subprocess
import tempfile

resolver = Path(__file__).resolve().parents[2] / 'tools/mister_storage.sh'


def check(mounts, expected=None, games='', symlink=False):
    with tempfile.TemporaryDirectory(prefix='mister-storage-') as tmp:
        root = Path(tmp).resolve()
        media = root / 'media'
        for drive in ('fat', 'usb0', 'usb2'):
            (media / drive / 'games/S32X').mkdir(parents=True)
        if symlink:
            (media / 'usb0/games/S32X/_LLM_TESTING').symlink_to(media / 'fat/games')
        table = root / 'mounts'
        table.write_text(''.join(f'/dev/test /media/{d} exfat {mode},sync 0 0\n'
                                 for d, mode in [('fat', 'rw'), *mounts]))
        # Redirect only the mount table and filesystem root. The awk filter
        # still sees the exact /media paths supplied by the real kernel.
        script = resolver.read_text().replace('/proc/mounts', '"$TABLE"')
        script = script.replace('candidate="$mount/games"', 'candidate="$ROOT$mount/games"')
        assert 'candidate="$ROOT$mount/games"' in script
        env = dict(os.environ, ROOT=str(root), TABLE=str(table),
                   GAMES_SSD=str(media / games / 'games') if games else '')
        result = subprocess.run(['sh', '-c', script], cwd=root, env=env,
                                capture_output=True, text=True)
        new = [p for p in media.glob('*/games/S32X/_LLM_TESTING') if not p.is_symlink()]
        if expected:
            dest = media / expected / 'games/S32X/_LLM_TESTING'
            assert result.returncode == 0 and result.stdout.strip() == str(dest), result
            assert new == [dest], new
        else:
            assert result.returncode != 0 and not new, result


check([])  # stale USB directories on an unmounted rig
check([('usb0', 'ro')])
check([('usb0', 'rw')], 'usb0')
check([('usb2', 'rw')], 'usb2')
check([('usb0', 'rw'), ('usb2', 'rw')])
check([('usb0', 'rw'), ('usb2', 'rw')], 'usb2', games='usb2')
check([('usb2', 'rw')], games='usb0')
check([('usb0', 'rw')], games='fat')
check([('usb0', 'rw')], symlink=True)
print('mister_storage: 9 SSD selection and fail-closed checks passed')
