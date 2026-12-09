#!/usr/bin/env python3
"""Flash the explicit files from a built Base factory bundle."""
import json
import hashlib
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'contracts'))
from artifact import validate_complete_recovery

if len(sys.argv) != 5:
    raise SystemExit('Usage: flash_factory.py PORT FACTORY_DIRECTORY VARIANT FLASH_MB')
port, directory = sys.argv[1], Path(sys.argv[2]).resolve()
variant = sys.argv[3]
image = directory/'full.bin'
try:
    flash_mb = int(sys.argv[4])
    catalog = json.loads((ROOT / 'catalog/base-boards.json').read_text())
    board = next((row for row in catalog['variants'] if row['name'] == variant), None)
    if board is None or flash_mb != board['flash_mb']:
        raise ValueError
    chip = board['target']
    flash = json.loads((directory / 'flasher_args.json').read_text())
    recovery = json.loads((directory / 'recovery.json').read_text())
    write_args = flash['write_flash_args']
    if (flash['extra_esptool_args']['chip'] != chip or recovery['target'] != chip
            or recovery['supported_boards'] != [variant] or write_args.count('--flash-size') != 1
            or write_args[write_args.index('--flash-size') + 1] != f'{flash_mb}MB'):
        raise ValueError
    # Check the requested whole-flash extent before handing the image to esptool.
    size = image.stat().st_size
    if size != flash_mb << 20:
        raise ValueError
    validate_complete_recovery(recovery, size)
    if hashlib.sha256(image.read_bytes()).hexdigest() != recovery.get('sha256'):
        raise ValueError
except (OSError, ValueError, KeyError, IndexError, TypeError, AttributeError):
    raise SystemExit('Invalid complete factory image/metadata; device was not written') from None
args = [sys.executable, '-m', 'esptool', '--chip', chip, '--port', port,
        '--baud', '460800', 'write-flash', *write_args, '0x0', str(image)]
subprocess.run(args, check=True)
