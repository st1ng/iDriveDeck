#!/usr/bin/env python3
"""Generates native/src/workers/shift_glyphs.h: the Barlow Condensed Bold glyphs of ShiftDeck's cluster/HUD strip.

The worker has no font engine, so the gear letters and the RPM digits are rasterised here, at build time, for each strip
height (72 for 248 x 72, 96 for 356 x 96), with exactly the placement and quantisation of the approved reference design:
coverage in 4 levels (0, 1/3, 2/3, 1) as round(v * 3 / 255), blended over black with Pillow's paste. The RPM figure comes in two forms: thousands with one decimal ("6.3", the default)
and the full number ("6300"). The C renderer (native/src/workers/shift_strip.c) only copies these coverage maps and
the blend table.

    python3 tools/shift_hud_glyphs.py --font /path/to/BarlowCondensed-Bold.ttf

Barlow Condensed is under the SIL Open Font License 1.1 (third-party/barlow-OFL.txt). Needs Pillow.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parents[1] / "native" / "src" / "workers" / "shift_glyphs.h"
HEIGHTS = (72, 96)
GEARS = "NRP12345678-"
WHITE, AMBER, RED = (242, 242, 236), (255, 176, 0), (255, 52, 28)
LEVELS = 3


def quantise(mask):
    return mask.point(lambda v: round(v * LEVELS / 255) * 255 // LEVELS)


def levels(mask):
    """the 4-level map of a quantised mask, its nonzero box: (x0, y0, w, h, [level...]) or None"""
    box = mask.getbbox()
    if not box:
        return None
    x0, y0, x1, y1 = box
    px = mask.load()
    data = [px[x, y] * LEVELS // 255 for y in range(y0, y1) for x in range(x0, x1)]
    return x0, y0, x1 - x0, y1 - y0, data


def draw_mask(size, xy, text, font):
    m = Image.new("L", size)
    ImageDraw.Draw(m).text(xy, text, font=font, fill=255)
    return quantise(m)


def blend_table():
    """Pillow's paste of each colour through each coverage level over black"""
    rows = []
    for col in (WHITE, AMBER, RED):
        row = []
        for lv in range(LEVELS + 1):
            im = Image.new("RGB", (1, 1))
            im.paste(Image.new("RGB", (1, 1), col), (0, 0), Image.new("L", (1, 1), lv * 255 // LEVELS))
            row.append(im.getpixel((0, 0)))
        rows.append(row)
    return rows


FIGURE = "0123456789."


def figure(rf, H, shown):
    """the figure's glyphs at one size: (levels, advance) per FIGURE character, right edges, bottom; checked against
    Pillow's own string for every text in shown"""
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    glyphs = []
    for c in FIGURE:
        lv = levels(draw_mask((rf.size * 3, H * 2), (0, 0), c, rf))
        adv = rf.getlength(c)
        assert adv == int(adv), "an advance is not whole: per-glyph composition would not match"
        glyphs.append((lv, int(adv)))
    # The figure is placed by its bbox (right edge bb[2], bottom bb[3]); check that both follow from the glyphs,
    # and that drawing glyph by glyph at whole advances is exactly Pillow's string, for every figure shown.
    bottom = max(probe.textbbox((0, 0), t, font=rf)[3] for t in shown)
    for t in shown:
        bb = probe.textbbox((0, 0), t, font=rf)
        pen = sum(glyphs[FIGURE.index(c)][1] for c in t[:-1])
        assert bb[3] == bottom, t
        assert bb[2] == pen + probe.textbbox((0, 0), t[-1], font=rf)[2], t
        whole = draw_mask((rf.size * 6, H * 2), (8, 0), t, rf)
        comp = Image.new("L", whole.size)
        x = 8
        for c in t:
            comp = ImageChops.lighter(comp, draw_mask(whole.size, (x, 0), c, rf))
            x += glyphs[FIGURE.index(c)][1]
        assert whole.tobytes() == comp.tobytes(), "glyph composition differs for " + t
    rights = [probe.textbbox((0, 0), c, font=rf)[2] for c in FIGURE]
    return glyphs, rights, bottom


def face(path, H):
    s = H / 72.0
    gf = ImageFont.truetype(path, int(round(84 * s)))
    gw = int(round(52 * s))
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    gears = []
    for g in GEARS:
        bb = probe.textbbox((0, 0), g, font=gf)
        xy = ((gw - (bb[2] - bb[0])) / 2 - bb[0], (H - (bb[3] - bb[1])) / 2 - bb[1])
        gears.append(levels(draw_mask((gw * 3, H), xy, g, gf)))   # placed as in the strip: the box is absolute
    # The RPM figure: in thousands with one decimal ("6.3", the tachometer's x1000 scale) at 40, or in full
    # ("6300") at 34. Both from 0 to 9900 in 100 RPM steps.
    thousands = figure(ImageFont.truetype(path, int(round(40 * s))), H, ["%.1f" % (n / 10.0) for n in range(100)])
    full = figure(ImageFont.truetype(path, int(round(34 * s))), H, ["%d" % (n * 100) for n in range(100)])
    return gears, thousands, full


def pack(data):
    out = []
    for i in range(0, len(data), 4):
        q = data[i:i + 4] + [0] * (4 - len(data[i:i + 4]))
        out.append(q[0] | q[1] << 2 | q[2] << 4 | q[3] << 6)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--font", required=True, help="Barlow Condensed Bold (weight 700) TTF")
    ap.add_argument("--out", default=str(OUT))
    a = ap.parse_args()
    blob, lines = [], []
    lines.append("/* Generated by tools/shift_hud_glyphs.py from Barlow Condensed Bold (SIL OFL 1.1, third-party/barlow-OFL.txt). */")
    lines.append("/* Do not edit. Coverage in 4 levels, 2 bits a pixel, row by row, first pixel in the low bits. */")
    lines.append("#ifndef SHIFT_GLYPHS_H\n#define SHIFT_GLYPHS_H\n\n#include <stdint.h>\n")
    lines.append("struct shift_glyph { int16_t x, y; uint16_t w, h; uint32_t at; };")
    lines.append("/* The RPM figure's characters \"%s\", relative to the figure's drawing origin. */" % FIGURE)
    lines.append("struct shift_figure {")
    lines.append("    struct shift_glyph glyph[%d];" % len(FIGURE))
    lines.append("    uint8_t advance[%d], right[%d]; /* whole-pixel advance; bbox right edge of the glyph alone */" % (len(FIGURE), len(FIGURE)))
    lines.append("    uint8_t bottom;                /* bbox bottom of any figure */\n};")
    lines.append('static const char kShiftFigure[] = "%s";' % FIGURE)
    lines.append("struct shift_face {\n    unsigned height;\n    struct shift_glyph gear[%d];   /* \"%s\", placed in the strip */" % (len(GEARS), GEARS))
    lines.append("    struct shift_figure thousands, full;   /* \"6.3\" at 40 px (at 72), \"6300\" at 34 px */\n};\n")
    lines.append('static const char kShiftGears[] = "%s";' % GEARS)
    tab = blend_table()
    lines.append("/* paste of white F2F2EC, amber FFB000, red FF341C through coverage 0..3 over black, as 0xRRGGBB */")
    lines.append("static const uint32_t kShiftBlend[3][4] = {")
    for row in tab:
        lines.append("    {" + ", ".join("0x%02X%02X%02X" % c for c in row) + "},")
    lines.append("};\n")
    faces = []
    def add(lv):
        if lv is None:
            return "{0, 0, 0, 0, 0}"
        x, y, w, h, data = lv
        at = len(blob)
        blob.extend(pack(data))
        return "{%d, %d, %d, %d, %d}" % (x, y, w, h, at)
    for H in HEIGHTS:
        gears, thousands, full = face(a.font, H)
        g = ", ".join(add(lv) for lv in gears)

        def fig(f):
            glyphs, rights, bottom = f
            return "{{%s},\n      {%s}, {%s}, %d}" % (", ".join(add(lv) for lv, _ in glyphs),
                                                     ", ".join(str(adv) for _, adv in glyphs),
                                                     ", ".join(map(str, rights)), bottom)
        faces.append("    {%d, {%s},\n     %s,\n     %s}," % (H, g, fig(thousands), fig(full)))
    lines.append("static const uint8_t kShiftGlyphBits[%d] = {" % len(blob))
    for i in range(0, len(blob), 24):
        lines.append("    " + ", ".join("0x%02x" % b for b in blob[i:i + 24]) + ",")
    lines.append("};\n")
    lines.append("static const struct shift_face kShiftFaces[%d] = {" % len(HEIGHTS))
    lines.extend(faces)
    lines.append("};\n\n#endif")
    Path(a.out).write_text("\n".join(lines) + "\n")
    print("%s: %d bytes of glyph data" % (a.out, len(blob)))


if __name__ == "__main__":
    main()
