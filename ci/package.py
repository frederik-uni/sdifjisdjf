"""Assemble a clean game-root package from CMake's installed Data tree."""
import argparse
import hashlib
import shutil
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DLL = Path('SKSE/Plugins/AEVRSSE.dll')
REQUIRED = [DLL, Path('SKSE/Plugins/AEVRSSE.ini'),
            Path('SKSE/CustomConsole/AEVRSSE.yaml'), Path('Scripts/AEVRSSE.pex')]
PHONE_FILES = ['README.md', 'server.py', 'index.html', 'style.css', 'app.js', 'apply_resolution.py', 'restart_mac.py', 'https.Caddyfile', 'supervise_mac.py', 'start_https.py',
               'videotoolbox_encoder.py', 'videotoolbox_encoder.swift']


def verify_dll(path):
    """Reject non-PE, non-x64, truncated or non-DLL output."""
    with path.open('rb') as f:
        dos = f.read(64)
        if len(dos) != 64 or dos[:2] != b'MZ':
            raise ValueError(f'Not a Windows PE binary: {path}')
        offset = struct.unpack_from('<I', dos, 60)[0]
        if offset < 64 or offset > path.stat().st_size - 26:
            raise ValueError(f'Invalid PE header offset: {path}')
        f.seek(offset)
        header = f.read(26)
    if (header[:4] != b'PE\0\0' or struct.unpack_from('<H', header, 4)[0] != 0x8664
            or not struct.unpack_from('<H', header, 22)[0] & 0x2000
            or struct.unpack_from('<H', header, 24)[0] != 0x20B):
        raise ValueError(f'Expected an x64 PE32+ DLL: {path}')


def package(installed, output):
    installed, output = Path(installed).resolve(), Path(output).resolve()
    if output.exists():
        raise ValueError(f'Output already exists; choose an empty new path: {output}')
    for relative in REQUIRED:
        if not (installed / relative).is_file() or not (installed / relative).stat().st_size:
            raise FileNotFoundError(f'Missing required install file: {relative}')
    verify_dll(installed / DLL)
    if installed in output.parents or output in installed.parents or installed == output:
        raise ValueError('Install source and package must be separate directories')
    shutil.copytree(installed, output / 'Data', ignore=shutil.ignore_patterns('*.pdb', '*.lib', '*.exp'))
    phone = output / 'PhoneVR'
    phone.mkdir()
    for name in PHONE_FILES:
        shutil.copy2(ROOT / 'PhoneVR' / name, phone / name)
    shutil.copytree(ROOT / 'presets', output / 'PhoneVR' / 'presets')
    if (ROOT / 'ANIMAL-VISION.md').is_file():
        shutil.copy2(ROOT / 'ANIMAL-VISION.md', phone / 'ANIMAL-VISION.md')
    shutil.copy2(ROOT / 'NATIVE-PHONEVR.md', output / 'NATIVE-PHONEVR.md')
    shutil.copy2(ROOT / 'INSTALL.md', output / 'INSTALL.md')
    # Use Python explicitly; Actions artifact ZIPs may strip executable bits.
    (phone / 'start-mac.command').write_text('#!/bin/sh\ncd -- "$(dirname -- "$0")" || exit 1\nexec python3 server.py\n', encoding='utf-8')
    (phone / 'start-windows.bat').write_text('@echo off\ncd /d "%~dp0"\npy -3 server.py\npause\n', encoding='utf-8')
    verify_dll(output / 'Data' / DLL)
    files = sorted(p for p in output.rglob('*') if p.is_file())
    hashes = [f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(output).as_posix()}' for p in files]
    (output / 'SHA256SUMS.txt').write_text('\n'.join(hashes) + '\n', encoding='utf-8')
    print(f'Packaged {len(files)} files: {output}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--installed', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    package(args.installed, args.output)
