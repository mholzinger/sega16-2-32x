#!/usr/bin/env python3
"""The ROM-end field follows the final file size, including half-MiB pages."""
import pathlib
import subprocess
import tempfile


ROOT = pathlib.Path(__file__).resolve().parents[2]
TOOL = ROOT / "tools" / "rom_header.py"


with tempfile.TemporaryDirectory() as tmp:
    rom = pathlib.Path(tmp) / "seven-pages.32x"
    data = bytearray(b"\xFF" * 0x380000)
    data[0x1A4:0x1A8] = (0x2FFFFF).to_bytes(4, "big")
    rom.write_bytes(data)

    bad = subprocess.run(
        ["python3", str(TOOL), "check", str(rom)],
        capture_output=True,
        text=True,
    )
    assert bad.returncode != 0 and "declares 0x002FFFFF" in bad.stderr

    subprocess.run(["python3", str(TOOL), "sync-end", str(rom)], check=True)
    subprocess.run(["python3", str(TOOL), "check", str(rom)], check=True)
    assert rom.read_bytes()[0x1A4:0x1A8] == (0x37FFFF).to_bytes(4, "big")

print("rom header: PASS")
