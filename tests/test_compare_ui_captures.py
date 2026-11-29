"""Check the Mac screenshot comparator using generated, unbranded images."""
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib


def write_rgb_png(path, width, height, pixels):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    row_bytes = width * 3
    rows = b"".join(b"\x00" + pixels[i:i + row_bytes] for i in range(0, len(pixels), row_bytes))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"
                     + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


@unittest.skipUnless(sys.platform == "darwin" and shutil.which("swiftc"), "requires macOS ImageIO and Swift")
class CaptureComparisonTests(unittest.TestCase):
    def test_full_image_subregion_and_mismatch(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = Path(__file__).resolve().parents[1] / "scripts/compare_ui_captures.swift"
            executable = root / "compare"
            subprocess.run(["swiftc", "-O", "-module-cache-path", str(root / "modules"), str(source),
                            "-o", str(executable)], check=True)
            ref, candidate = root / "original.png", root / "candidate.png"
            write_rgb_png(ref, 2, 2, bytes(12))
            # The one changed pixel is in the upper-right, checking the origin as well as its size.
            write_rgb_png(candidate, 2, 2, bytes(3) + bytes([255, 255, 255]) + bytes(6))
            def compare(*regions):
                return subprocess.run([str(executable), str(ref), str(candidate), *regions],
                                      text=True, capture_output=True)

            full = compare()
            self.assertEqual(full.returncode, 0, full.stderr)
            self.assertEqual(json.loads(full.stdout)["image"], {"exact": 3, "pixels": 4, "percentExact": 75})
            cropped = compare("top-right", "1", "0", "1", "1", "bottom", "0", "1", "2", "1")
            self.assertEqual(cropped.returncode, 0, cropped.stderr)
            self.assertEqual(json.loads(cropped.stdout)["top-right"]["exact"], 0)
            self.assertEqual(json.loads(cropped.stdout)["bottom"]["exact"], 2)
            self.assertEqual(compare("invalid", "1", "0", "2", "1").returncode, 2)
            write_rgb_png(candidate, 1, 1, bytes(3))
            self.assertEqual(compare().returncode, 2)
