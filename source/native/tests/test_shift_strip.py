"""The C strip renderer against the approved reference pictures (tests/fixtures/shift_strip, exported from the
reference renderer with 3 coverage levels). The goldens come from the approved reference renderer (render5.py) with its
zone fractions changed to 0.85 / 0.95 and its amber tone from 85 % (see docs/CLUSTERHUD.md, "Reference pictures");
everything added after it (hysteresis, anticipation, limiter, top gear) has the C renderer as its reference. The
pictures match exactly; the check allows a handful of pixels off by a little so that a different libm rint cannot
fail it, and reports how far off it is."""
from pathlib import Path
import struct
import subprocess
import unittest
import zlib

BUILD = Path(__file__).resolve().parents[1] / "build"
FIX = Path(__file__).resolve().parent / "fixtures" / "shift_strip"
# gear, RPM, tone of the gear and figure, bar (the reference shows a shift light without hysteresis or anticipation:
# amber from 85 % of the bar, red at the shift point 6500; its "flash off" is the limiter's off phase here)
STATES = {"idle": ("N", 850, "white", "fill"), "cruise": ("3", 3600, "white", "fill"),
          "amber": ("3", 6100, "amber", "fill"), "near": ("2", 6300, "amber", "fill"),
          "shift": ("2", 6600, "red", "red"), "limiter-off": ("2", 6600, "red", "dark"),
          "near-full": ("2", 6300, "amber", "fill", "--full-rpm")}   # rpm_format=full: "6300" at 34 px


def png_rgb(path):
    """8-bit RGB, non-interlaced PNG (what the reference writes) as (w, h, bytes)"""
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, w = 8, b"", 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, colour, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert (depth, colour, interlace) == (8, 2, 0), path
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw, bpp, out, prev = zlib.decompress(idat), 3, bytearray(), bytearray(w * 3)
    stride = w * 3
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        out += line
        prev = line
    return w, h, bytes(out)


class ShiftStripTest(unittest.TestCase):
    def test_reference_pictures(self):
        for size in ((248, 72), (356, 96)):
            for name, (gear, rpm, tone, bar, *flags) in STATES.items():
                with self.subTest(size=size, state=name):
                    w, h, want = png_rgb(FIX / ("%dx%d_%s.png" % (size[0], size[1], name)))
                    got = subprocess.run([BUILD / "shift-strip-dump", *flags, str(w), str(h), gear, str(rpm), tone, bar],
                                         capture_output=True, check=True, timeout=10).stdout
                    self.assertEqual(len(got), len(want))
                    off = [(i // 3 % w, i // 3 // w, abs(a - b)) for i, (a, b) in enumerate(zip(got, want)) if a != b]
                    self.assertLessEqual(len(off), 6, off[:10])
                    self.assertTrue(all(d <= 16 for _, _, d in off), off[:10])

    def dump(self, *args):
        return subprocess.run([BUILD / "shift-strip-dump", *map(str, args)], capture_output=True, timeout=10)

    def test_unknown_gear_and_rpm(self):
        out = self.dump(248, 72, "x", -1, "white", "fill")
        self.assertEqual(out.returncode, 0)
        self.assertEqual(len(out.stdout), 248 * 72 * 3)
        self.assertEqual(self.dump(250, 72, "1", 1000, "white", "fill").returncode, 1)   # width not a multiple of 4

    def test_top_gear_has_no_red(self):
        # full bar in the top gear: the last zone amber, not red
        red, amber = bytes((255, 52, 28)), bytes((255, 176, 0))
        top = self.dump(248, 72, "6", 6500, "amber", "fill", 1).stdout
        normal = self.dump(248, 72, "6", 6500, "amber", "fill", 0).stdout
        px = lambda b, x, y: b[(y * 248 + x) * 3:(y * 248 + x) * 3 + 3]
        self.assertEqual(px(normal, 240, 15), red)
        self.assertEqual(px(top, 240, 15), amber)
        self.assertNotIn(red, [px(top, x, 15) for x in range(248)])


    def test_switches(self):
        px = lambda b, x, y: b[(y * 248 + x) * 3:(y * 248 + x) * 3 + 3]
        black, white = bytes(3), bytes((242, 242, 236))
        plain = self.dump(248, 72, "3", 6100, "amber", "fill").stdout
        no_gear = self.dump("--hide-gear", 248, 72, "3", 6100, "amber", "fill").stdout
        no_rpm = self.dump("--hide-rpm", 248, 72, "3", 6100, "amber", "fill").stdout
        both = self.dump("--hide-gear", "--hide-rpm", 248, 72, "3", 6100, "amber", "fill").stdout
        gear_box = [(x, y) for y in range(72) for x in range(52)]
        rpm_box = [(x, y) for y in range(36, 72) for x in range(120, 248)]
        self.assertTrue(any(px(plain, x, y) != black for x, y in gear_box))
        self.assertTrue(all(px(no_gear, x, y) == black for x, y in gear_box))
        self.assertTrue(all(px(no_rpm, x, y) == black for x, y in rpm_box))
        self.assertEqual([px(no_rpm, x, y) for x, y in gear_box], [px(plain, x, y) for x, y in gear_box])
        self.assertTrue(all(px(both, x, y) == black for x, y in gear_box + rpm_box))
        # the bar is the same whatever is hidden
        self.assertEqual([px(both, x, 15) for x in range(60, 248)], [px(plain, x, 15) for x in range(60, 248)])
        # amber digits, or white with --plain
        amber_px = {px(plain, x, y) for x, y in rpm_box}
        plain_digits = self.dump("--plain", 248, 72, "3", 6100, "amber", "fill").stdout
        white_px = {px(plain_digits, x, y) for x, y in rpm_box}
        self.assertIn(bytes((255, 176, 0)), amber_px)
        self.assertIn(white, white_px)
        self.assertNotIn(bytes((255, 176, 0)), white_px)
        # zones at 70 / 90: at 85 % of the bar the colour is red there and amber by default
        x = 66 + round(0.92 * (246 - 66))
        full_default = self.dump(248, 72, "3", 6500, "amber", "fill").stdout
        full_other = self.dump("--zones", 70, 90, 248, 72, "3", 6500, "amber", "fill").stdout
        self.assertEqual(px(full_default, x, 15), bytes((255, 176, 0)))
        self.assertEqual(px(full_other, x, 15), bytes((255, 52, 28)))
        # red from 100 %: no red zone at all
        no_red = self.dump("--zones", 85, 100, 248, 72, "3", 6500, "amber", "fill").stdout
        self.assertNotIn(bytes((255, 52, 28)), [px(no_red, x, 15) for x in range(248)])
        self.assertEqual(self.dump("--zones", 90, 80, 248, 72, "3", 6500, "amber", "fill").returncode, 1)


if __name__ == "__main__":
    unittest.main()
