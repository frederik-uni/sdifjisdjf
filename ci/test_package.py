import hashlib
import struct
import tempfile
import unittest
from pathlib import Path
from package import DLL, REQUIRED, PHONE_FILES, package, verify_dll


def fixture_dll(path, machine=0x8664):
    # Minimal synthetic PE header to test the packager, not executable code.
    header = bytearray(256)
    header[:2] = b'MZ'
    struct.pack_into('<I', header, 60, 64)
    header[64:68] = b'PE\0\0'
    struct.pack_into('<H', header, 68, machine)
    struct.pack_into('<H', header, 86, 0x2000)
    struct.pack_into('<H', header, 88, 0x20B)
    path.write_bytes(header)


class PackageTests(unittest.TestCase):
    def test_complete_install(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            source, out = base / 'installed', base / 'package'
            for file in REQUIRED:
                path = source / file
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'fixture')
            fixture_dll(source / DLL)
            (source / DLL.with_suffix('.pdb')).write_bytes(b'debug')
            package(source, out)
            self.assertTrue((out / 'Data' / DLL).is_file())
            self.assertFalse((out / 'Data' / DLL.with_suffix('.pdb')).exists())
            for file in PHONE_FILES:
                self.assertTrue((out / 'PhoneVR' / file).is_file())
            for line in (out / 'SHA256SUMS.txt').read_text().splitlines():
                sha, name = line.split('  ', 1)
                self.assertEqual(sha, hashlib.sha256((out / name).read_bytes()).hexdigest())
            with self.assertRaises(ValueError):
                package(source, out)
    def test_missing_and_invalid(self):
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            with self.assertRaises(FileNotFoundError):
                package(base / 'missing', base / 'out')
            path = base / 'bad.dll'
            path.write_bytes(b'not a dll')
            with self.assertRaises(ValueError):
                verify_dll(path)
            fixture_dll(path, 0x14c)
            with self.assertRaises(ValueError):
                verify_dll(path)


if __name__ == '__main__':
    unittest.main()
