"""Compile and run the isolated macOS hardware encoder smoke test."""
import pathlib
import platform
import subprocess
import tempfile
import sys

def main():
    if platform.system() != 'Darwin':
        print('VideoToolbox probe requires macOS.', file=sys.stderr)
        return 2
    try:
        with tempfile.TemporaryDirectory() as tmp:
            binary = pathlib.Path(tmp) / 'probe'
            subprocess.run(['xcrun', 'swiftc', str(pathlib.Path(__file__).with_name('videotoolbox_probe.swift')), '-o', str(binary)], check=True, timeout=90)
            return subprocess.run([str(binary)], timeout=15).returncode
    except (OSError, subprocess.SubprocessError) as exc:
        print(f'Probe failed: {exc}', file=sys.stderr)
        return 1

if __name__ == '__main__':
    sys.exit(main())
