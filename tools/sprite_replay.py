#!/usr/bin/env python3
"""Replay the assisted flat Launcher route and check consecutive presented frames.

A replay mismatch is a fixture error (exit 2), never a pass or a graphics
regression (exit 1). See docs/performance/SPRITE-REPLAY.md for the calibration.
"""
import argparse
import csv
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image


# Inclusive video windows, first logic tick and digest of the complete 1 KiB
# sprite table on EVERY video frame. Matched on 03a0edcd and 7860f574.
WINDOWS = {
    'zombie': (6034, 6309, 4514, '1a341f06fd5c8c7655a436b2dc81e4546523aca7bdac0ffd317b6d6b0e884486'),
    'aggar': (8000, 9089, 6480, '1e54549f6564d29e3d66fd069ce1a304e816948bfa11f6fde344bb99f51657af'),
}
PORTRAIT = (10390, 10405, 10410)
END = 10510
NATIVE = (1415, 243)
SIZE = (352, 243)


def samples():
    for scene, (start, end, _, _) in WINDOWS.items():
        for frame in range(start, end + 1):
            yield scene, frame
    for frame in PORTRAIT:
        yield 'crystal', frame


def capture(rom, ares, out):
    """Use a fresh directory, so an interrupted run cannot reuse old images."""
    out.mkdir(parents=True, exist_ok=False)
    frames = out / 'frames'
    frames.mkdir()
    (out / 'input.csv').write_text('600,a,1\n610,a,0\n')
    cmd = [ares, '--frames', str(END), '--input', 'input.csv',
           '--gameframe', 'sdram:0x2fc2a', '--gameframe-log', 'state.csv',
           '--gameframe-watch', 'sdram:0x28400:0x400',
           '--gameframe-watch', 'sdram:0x2fc94:0x2',
           '--gameframe-watch', 'sdram:0x2fd42:0x2',
           '--trace-flip', 'flips.csv']
    for _, frame in samples():
        cmd.extend(['--screenshot', f'{frame}:frames/{frame}.png'])
    with (out / 'ares.log').open('w') as log:
        subprocess.run(cmd + [rom], cwd=out, check=True, stdout=log,
                       stderr=subprocess.STDOUT, timeout=600)
    # ares emits uncompressed PNGs. Store the exact analysis grid losslessly.
    for _, frame in samples():
        path = frames / f'{frame}.png'
        with Image.open(path) as im:
            if im.size != NATIVE:
                raise ValueError(f'frame {frame}: unsupported ares geometry {im.size}')
            small = im.convert('RGB').resize(SIZE, Image.Resampling.NEAREST)
        small.save(path)
    meta = dict(rom=rom.name, sha256=hashlib.sha256(rom.read_bytes()).hexdigest(),
                ares=str(ares), frames=END)
    (out / 'capture.json').write_text(json.dumps(meta, indent=2) + '\n')


def verify_route(rows):
    """Check inputs to rendering independently of what the screen shows."""
    if len(rows) != END or any(int(r['frame']) != i for i, r in enumerate(rows)):
        raise ValueError('incomplete or out-of-order gameframe log')
    for scene, (first, last, tick, expected) in WINDOWS.items():
        digest = hashlib.sha256()
        for i in range(first, last + 1):
            row = rows[i]
            if int(row['gameframe']) != tick + i - first:
                raise ValueError(f'{scene}: unexpected game tick at video frame {i}')
            table = bytes.fromhex(row['sdram:0x28400:0x400'])
            if len(table) != 1024:
                raise ValueError(f'{scene}: short sprite table at frame {i}')
            digest.update(table)
        if digest.hexdigest() != expected:
            raise ValueError(f'{scene}: sprite records differ from the calibrated route')
    for i in PORTRAIT:
        countdown = 381 - (i - PORTRAIT[0])
        bank = int(rows[i]['sdram:0x2fc94:0x2'], 16) & 7
        if int(rows[i]['gameframe']) != countdown or bank != 2:
            raise ValueError(f'crystal: expected portrait countdown and tile bank 2 at frame {i}')
    if int(rows[-1]['sdram:0x2fd42:0x2'], 16) >> 8 != 1:
        raise ValueError('replay did not reach level 2')


def inspect_frame(scene, image):
    """Return one reason per bad frame, or None. Coordinates are on the capture grid."""
    if image.size != SIZE:
        raise ValueError(f'unexpected image size {image.size}')
    # Cast before channel arithmetic. uint8 plus a threshold can wrap.
    rgb = np.asarray(image.convert('RGB'), dtype=np.int16)[10:210, 14:340]
    if scene == 'zombie':
        body = rgb[116:164, 80:170]
        r, g, b = body.transpose(2, 0, 1)
        cloth = (b > g + 12) & (r > g + 10)
        pixels = int(cloth.sum())
        if pixels < 100:
            return f'missing torso ({pixels} purple pixels)'
        if pixels > 400 or (cloth[:, :-1] & cloth[:, 1:]).sum() < 45:
            return 'garbled torso (unexpected coverage or fragmented cloth)'
    elif scene == 'aggar':
        body = rgb[110:164, 241:272]
        # The background is gray. The solid red hit flash is intentional.
        gap = int((body.max(2) == body.min(2)).sum(1).max())
        if gap >= 12:
            return f'background showing through Aggar ({gap} gray pixels on one row)'
        if (body[..., 0] > body[..., 1] + 15).sum() < 1300:
            return 'unexpected Aggar body colors'
        # A scrambled pattern can have the correct color histogram. Adjacent
        # pixels still agree often in the real art, even during damage flashes.
        if (body[:, :-1] == body[:, 1:]).all(2).sum() < 500:
            return 'fragmented Aggar body pattern'
    elif scene == 'crystal':
        for x in (25, 300):
            r, g, b = rgb[50, x]
            if not (b > r > g + 60):
                return 'missing purple backdrop'
        center = rgb[62:144, 121:201]
        repeated = (center[:, :-8] == center[:, 8:]).all(2).mean()
        if repeated > 0.75 or (center[..., 0] < 160).mean() > 0.10:
            return 'repeated patterns or dark holes over portrait'
    else:
        raise ValueError(f'unknown scene {scene}')
    return None


def compare_grid(image, reference):
    """Report even one changed pixel, including garbling outside the body boxes."""
    if image.size != SIZE or reference.size != SIZE:
        raise ValueError('unexpected comparison geometry')
    changed = np.any(np.asarray(image.convert('RGB')) != np.asarray(reference.convert('RGB')), axis=2)
    if changed.any():
        y, x = np.argwhere(changed)[0]
        return f"{changed.sum()} pixels differ from reference, first at ({x}, {y})"
    return None


def audit(out, reference=None):
    if reference is not None:
        if reference.resolve() == out.resolve():
            raise ValueError('use a separate known-good reference capture')
        if audit(reference)['status'] != 'PASS':
            raise ValueError('reference fails the visual checks')

    meta = json.loads((out / 'capture.json').read_text())
    if meta['frames'] != END or not meta['rom']:
        raise ValueError('unexpected capture metadata')
    with (out / 'state.csv').open() as f:
        rows = list(csv.DictReader(f))
    verify_route(rows)
    with (out / 'flips.csv').open() as f:
        flips = {int(r['frame']) for r in csv.DictReader(f) if r['event'] == 'flip'}
    results = {}
    for scene, frame in samples():
        entry = results.setdefault(scene, dict(checked=0, failures=[]))
        with Image.open(out / 'frames' / f'{frame}.png') as im:
            reason = inspect_frame(scene, im)
            if reference is not None and not reason:
                with Image.open(reference / 'frames' / f'{frame}.png') as other:
                    reason = compare_grid(im, other)
        entry['checked'] += 1
        if reason:
            entry['failures'].append(dict(frame=frame, tick=int(rows[frame]['gameframe']),
                                          reason=reason))
    for scene, (start, end, _, _) in WINDOWS.items():
        count = sum(start <= i <= end for i in flips)
        if not count:
            raise ValueError(f'{scene}: missing framebuffer flips')
        results[scene]['flip_frames'] = count
    return dict(capture=meta, scenes=results, reference=str(reference) if reference else None,
                status='FAIL' if any(r['failures'] for r in results.values()) else 'PASS')


def report(out, result):
    (out / 'report.json').write_text(json.dumps(result, indent=2) + '\n')
    lines = [f"# Sprite replay — {result['status']}", '', result['capture']['rom'],
             '', '| Scene | Checked | Failed | Flip frames |', '|---|---:|---:|---:|']
    details = []
    for scene, entry in result['scenes'].items():
        bad = entry['failures']
        lines.append(f"| {scene} | {entry['checked']} | {len(bad)} | {entry.get('flip_frames', '—')} |")
        for fail in bad:
            i = fail['frame']
            links = ' · '.join(f'[{j}](frames/{j}.png)' for j in (i - 1, i, i + 1)
                              if (out / 'frames' / f'{j}.png').is_file())
            details.append(f"- {scene} at frame {i}, tick {fail['tick']} — {fail['reason']} ({links})")
    lines += ['', 'Assisted level-one replay. Flip counts are informational.']
    if result['reference']:
        lines.append(f"Exact comparison against `{result['reference']}`.")
    lines += ['', *details]
    (out / 'report.md').write_text('\n'.join(lines) + '\n')
    print('\n'.join(lines[:9]))
    print(out / 'report.md')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('rom', type=Path, nargs='?', help='assisted sprite-replay.32x')
    parser.add_argument('--ares', default=os.getenv('ARES', 'ares-headless'))
    parser.add_argument('--out', type=Path, help='new directory for this capture')
    parser.add_argument('--audit', type=Path, help='recheck a saved capture without emulation')
    parser.add_argument('--reference', type=Path, help='require exact pixels from a known-good capture directory')
    args = parser.parse_args()
    if bool(args.rom) == bool(args.audit) or (args.audit and args.out):
        parser.error('specify ROM [--out NEW_DIR] or --audit CAPTURE_DIR')
    out = args.audit
    try:
        if args.rom:
            exe = shutil.which(args.ares)
            if not exe:
                raise ValueError('point ARES at ares-headless with --gameframe-watch and --trace-flip')
            if not args.rom.is_file():
                raise ValueError(f'missing replay ROM {args.rom}')
            if args.out:
                out = args.out.resolve()
            else:
                root = Path('build/sprite-replay')
                root.mkdir(parents=True, exist_ok=True)
                out = Path(tempfile.mkdtemp(dir=root)) / 'capture'
            lock = Path.home() / '.cache/sega16-2-32x/emu.lock'
            lock.parent.mkdir(parents=True, exist_ok=True)
            print(f'Capturing to {out}', flush=True)
            with lock.open('a') as handle:
                fcntl.flock(handle, fcntl.LOCK_EX)
                capture(args.rom.resolve(), Path(exe).resolve(), out)
        result = audit(out, args.reference)
        report(out, result)
        return int(result['status'] == 'FAIL')
    except (OSError, ValueError, KeyError, TypeError, csv.Error, subprocess.SubprocessError) as error:
        # Subprocess errors may include all 1,369 screenshot arguments.
        if isinstance(error, subprocess.SubprocessError):
            error = f'ares failed or timed out, see {out}/ares.log'
        # A re-audit can discover a truncated log or a lost image. Do not
        # leave the previous success visible as the latest result.
        if args.audit and (out / 'capture.json').is_file():
            try:
                invalid = dict(status='INVALID', reason=str(error))
                (out / 'report.json').write_text(json.dumps(invalid, indent=2) + '\n')
                (out / 'report.md').write_text(f'# Sprite replay — INVALID\n\n{error}\n')
            except OSError as write_error:
                print(f'Could not update report: {write_error}', file=sys.stderr)
        print(f'INVALID replay: {error}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())
