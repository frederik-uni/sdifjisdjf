"""Build and run the Mac hardware encoder that PhoneVR uses from CrossOver."""
import pathlib
import platform
import subprocess
import sys

SOURCE = pathlib.Path(__file__).with_name('videotoolbox_encoder.swift')
BINARY = pathlib.Path.home() / 'Library/Caches/PhoneVR/videotoolbox_encoder'

def build(binary=BINARY):
    if not binary.exists() or binary.stat().st_mtime < SOURCE.stat().st_mtime:
        binary.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(['xcrun', 'swiftc', '-O', str(SOURCE), '-o', str(binary)], check=True, timeout=300)
    return binary

def main():
    if platform.system() != 'Darwin':
        print('VideoToolbox requires macOS.', file=sys.stderr)
        return 2
    try:
        return subprocess.run([str(build()), *sys.argv[1:]]).returncode
    except KeyboardInterrupt:
        return 0
    except (OSError, subprocess.SubprocessError) as exc:
        print(f'Encoder helper failed: {exc}', file=sys.stderr)
        return 1

if __name__ == '__main__':
    sys.exit(main())
