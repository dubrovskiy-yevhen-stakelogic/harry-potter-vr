#!/usr/bin/env python3
# Bakes the letters of the VR panels into src/quest/include/hpvr/quest_vr_font_data.h.
#   kBody / kSmall / kBig - Open Sans Condensed (SIL Open Font License 1.1, docs/THIRD-PARTY-NOTICES.md).
#   kTitle / kLabel       - serif capitals drawn by the code below, no font file behind them.
#                           Characters they lack come from Open Sans at the same height.
# Needs Python with Pillow:
#   python -I tools/fonts/bake_vr_panel_fonts.py --font OpenSans.ttf [--preview preview.png]
import argparse
import math
import os
from PIL import Image, ImageChops, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser()
ap.add_argument("--font", required=True, help="Open Sans variable font (weight and width axes)")
ap.add_argument("--out", default=os.path.join(HERE, "../../src/quest/include/hpvr/quest_vr_font_data.h"))
ap.add_argument("--preview", default="")
a = ap.parse_args()

CHARS = [chr(c) for c in range(32, 127)]
SCALE = 8  # supersampling of the drawn capitals

# ---- serif capitals: units of 1/1000 cap height, y up from the baseline ----
THICK, THIN, SERIF, SLAB = 158, 76, 66, 44


class Pen:
    """Draws one capital into a large mask."""

    def __init__(self, cap):
        self.k = cap * SCALE / 1000.0
        self.pad = 260
        self.size = (int(1700 * self.k), int(1560 * self.k))
        self.mask = Image.new("L", self.size)

    def p(self, x, y):
        return ((x + self.pad) * self.k, (1240 - y) * self.k)

    def blank(self):
        return Image.new("L", self.size)

    def poly(self, pts, fill=255):
        ImageDraw.Draw(self.mask).polygon([self.p(*q) for q in pts], fill=fill)

    def curve(self, p0, c, p1, n=14):
        return [((1 - t) ** 2 * p0[0] + 2 * t * (1 - t) * c[0] + t * t * p1[0],
                 (1 - t) ** 2 * p0[1] + 2 * t * (1 - t) * c[1] + t * t * p1[1]) for t in [i / n for i in range(n + 1)]]

    # A foot (y 0, up) or a head (y 1000, down) with bracketed serifs around a stem edge pair.
    def serif(self, left, right, y, up, slant=0.0, outer=(SERIF, SERIF)):
        s = 1 if up else -1
        lo, hi = left - outer[0], right + outer[1]
        rise = 120
        pts = [(lo, y), (lo, y + s * SLAB * .62)]
        pts += self.curve((lo + 8, y + s * SLAB), (left + slant * 40, y + s * SLAB * 1.15), (left + slant * rise, y + s * rise))
        pts += self.curve((right + slant * rise, y + s * rise), (right + slant * 40, y + s * SLAB * 1.15), (hi - 8, y + s * SLAB))
        pts += [(hi, y + s * SLAB * .62), (hi, y)]
        self.poly(pts)

    def stem(self, x, w=THICK, y0=0, y1=1000, foot=True, head=True):
        self.poly([(x, y0), (x + w, y0), (x + w, y1), (x, y1)])
        if foot:
            self.serif(x, x + w, y0, True)
        if head:
            self.serif(x, x + w, y1, False)

    # A slanted stroke; its ends are cut level. x are the left edges.
    def diag(self, x0, y0, x1, y1, w):
        self.poly([(x0, y0), (x0 + w, y0), (x1 + w, y1), (x1, y1)])

    def bar(self, x0, x1, y, h=THIN):
        self.poly([(x0, y - h / 2), (x1, y - h / 2), (x1, y + h / 2), (x0, y + h / 2)])

    # The arm of E, F, L, T, Z: a thin bar that ends in a wedge.
    def arm(self, x0, x1, y, drop, side=1):
        t = THIN / 2
        self.bar(x0, x1, y)
        inner = x1 - side * 96
        s = -1 if drop < 0 else 1
        self.poly(self.curve((inner, y + s * t * .4), (x1 - side * 26, y + s * t), (x1 - side * 4, y + drop)) +
                  [(x1 + side * 16, y + drop), (x1 + side * 16, y - s * t), (inner, y - s * t)])

    def ellipse_mask(self, cx, cy, rx, ry):
        m = self.blank()
        x0, y0 = self.p(cx - rx, cy + ry)
        x1, y1 = self.p(cx + rx, cy - ry)
        ImageDraw.Draw(m).ellipse([x0, y0, x1, y1], fill=255)
        return m

    # A ring with thick sides and thin top and bottom; clip: keep only this rectangle.
    def ring(self, cx, cy, rx, ry, thick=THICK * 1.06, thin=THIN * .92, clip=None, tilt=0):
        m = ImageChops.subtract(self.ellipse_mask(cx, cy, rx, ry),
                                self.ellipse_mask(cx + tilt, cy, rx - thick, ry - thin))
        if clip:
            keep = self.blank()
            ImageDraw.Draw(keep).polygon([self.p(*q) for q in clip], fill=255)
            m = ImageChops.multiply(m, keep)
        self.mask = ImageChops.lighter(self.mask, m)

    # A stroke along points with its own width at each point.
    def brush(self, pts, widths):
        d = ImageDraw.Draw(self.mask)
        left, right = [], []
        for i, (x, y) in enumerate(pts):
            x0, y0 = pts[max(0, i - 1)]
            x1, y1 = pts[min(len(pts) - 1, i + 1)]
            n = math.hypot(x1 - x0, y1 - y0) or 1
            nx, ny = -(y1 - y0) / n, (x1 - x0) / n
            w = widths[i] / 2
            left.append((x + nx * w, y + ny * w))
            right.append((x - nx * w, y - ny * w))
        for i in range(len(pts) - 1):
            d.polygon([self.p(*q) for q in (left[i], left[i + 1], right[i + 1], right[i])], fill=255)
            cx, cy = self.p(*pts[i])
            r = widths[i] / 2 * self.k
            d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=255)


def spline(knots, n=26):
    """Catmull-Rom through (x, y, width) knots."""
    out = []
    k = [knots[0]] + list(knots) + [knots[-1]]
    for i in range(1, len(k) - 2):
        for s in range(n):
            t = s / n
            out.append(tuple(.5 * (2 * k[i][j] + (k[i + 1][j] - k[i - 1][j]) * t +
                                   (2 * k[i - 1][j] - 5 * k[i][j] + 4 * k[i + 1][j] - k[i + 2][j]) * t * t +
                                   (3 * k[i][j] - k[i - 1][j] - 3 * k[i + 1][j] + k[i + 2][j]) * t ** 3) for j in range(3)))
    out.append(knots[-1])
    return [(q[0], q[1]) for q in out], [q[2] for q in out]


def capital(ch, cap):
    """(mask, advance in units) or None."""
    g = Pen(cap)
    T, t = THICK, THIN
    if ch == "A":
        g.diag(75, 0, 395, 1010, t * 1.12)
        g.diag(655, 0, 345, 1010, T * 1.08)
        g.bar(215, 650, 330)
        g.serif(75, 75 + t * 1.12, 0, True, .3, (70, 62))
        g.serif(655, 655 + T * 1.08, 0, True, -.3, (52, 62))
        adv = 900
    elif ch == "B":
        g.stem(80)
        g.ring(330, 745, 235, 255, clip=[(330, 400), (700, 400), (700, 1100), (330, 1100)])
        g.ring(350, 262, 280, 262, clip=[(350, -100), (800, -100), (800, 600), (350, 600)])
        for x1, y in ((332, 1000 - t * .46), (352, 507), (352, t * .46)):
            g.bar(200, x1, y, t * .92)
        adv = 700
    elif ch in "CG":
        g.ring(500, 500, 460, 520, clip=[(-100, -200), (760, -200), (760, 120), (560, 400), (560, 600), (760, 830), (760, 1200), (-100, 1200)])
        g.poly(g.curve((700, 905), (790, 860), (812, 700)) + [(846, 700), (846, 985), (812, 985), (790, 945)])
        if ch == "C":
            p, w = spline([(690, 72, 104), (770, 124, 84), (832, 204, 50), (858, 262, 24)])
            g.brush(p, w)
        else:
            g.poly([(690, 60), (770, 78), (848, 130), (848, 400), (690, 400)])
            g.serif(690, 848, 430, False, outer=(70, 62))
        adv = 900 if ch == "C" else 960
    elif ch == "D":
        g.stem(80)
        g.ring(390, 500, 480, 500, clip=[(390, -200), (1100, -200), (1100, 1200), (390, 1200)])
        g.bar(200, 392, 1000 - t * .46, t * .92)
        g.bar(200, 392, t * .46, t * .92)
        adv = 930
    elif ch in "EF":
        g.stem(80, foot=True)
        g.arm(200, 600, 1000 - t / 2, -200)
        g.bar(200, 500, 515)
        g.poly([(480, 415), (516, 415), (516, 615), (480, 615)])
        if ch == "E":
            g.arm(200, 630, t / 2, 210)
        adv = 700 if ch == "E" else 650
    elif ch == "H":
        g.stem(80)
        g.stem(690)
        g.bar(200, 720, 515)
        adv = 930
    elif ch == "I":
        g.stem(80)
        adv = 318
    elif ch == "J":
        g.stem(170, y0=170, foot=False)
        p, w = spline([(249, 260, T), (238, 80, T * .92), (150, -60, 100), (30, -120, 46)])
        g.brush(p, w)
        adv = 405
    elif ch == "K":
        g.stem(80)
        g.diag(210, 420, 610, 1000, t * 1.2)
        g.diag(650, 0, 330, 610, T * 1.12)
        g.serif(610, 610 + t * 1.2, 1000, False, -.45, (70, 60))
        g.serif(650, 650 + T * 1.12, 0, True, -.35, (40, 62))
        adv = 860
    elif ch == "L":
        g.stem(80)
        g.arm(200, 610, t / 2, 230)
        adv = 670
    elif ch == "M":
        g.diag(95, 0, 165, 1000, t * 1.05)
        g.diag(470, 0, 165, 1000, T * 1.0)
        g.diag(470, 0, 830, 1000, t * 1.1)
        g.diag(880, 0, 800, 1000, T * 1.04)
        g.poly([(165, 1000), (90, 1000), (90, 965), (180, 930)])
        g.poly([(940, 1000), (1035, 1000), (1035, 965), (950, 930)])
        g.serif(95, 95 + t * 1.05, 0, True, .05, (62, 62))
        g.serif(880, 880 + T * 1.04, 0, True, -.05, (62, 62))
        adv = 1130
    elif ch == "N":
        g.stem(100, t * 1.1, head=False)
        g.diag(715, -10, 100, 1000, T * 1.16)
        g.stem(800, t * 1.1, foot=False)
        g.poly([(110, 1000), (30, 1000), (30, 962), (130, 900)])
        adv = 960
    elif ch in "OQ":
        g.ring(500, 500, 460, 520)
        if ch == "Q":
            p, w = spline([(520, 30, 60), (640, -40, T * .8), (800, -150, T * .8), (980, -190, 46)])
            g.brush(p, w)
        adv = 1000
    elif ch in "PR":
        g.stem(80)
        cy, ry = (725, 275) if ch == "P" else (740, 260)
        g.ring(345, cy, 262, ry, clip=[(345, 200), (800, 200), (800, 1100), (345, 1100)])
        g.bar(200, 347, 1000 - t * .46, t * .92)
        g.bar(200, 347, cy - ry + t * .46, t * .92)
        if ch == "R":
            g.diag(655, 0, 330, 510, T * 1.14)
            g.serif(655, 655 + T * 1.14, 0, True, -.45, (30, 66))
        adv = 680 if ch == "P" else 850
    elif ch == "S":
        p, w = spline([(520, 800, 62), (430, 936, 66), (300, 966, 74), (165, 880, 128), (170, 700, T * 1.0), (340, 545, T * 1.14),
                       (512, 380, T * 1.1), (520, 180, T * .96), (380, 48, 84), (230, 34, 66), (95, 190, 58)])
        g.brush(p, w)
        g.poly([(500, 985), (540, 985), (548, 700), (512, 700), (470, 860)])
        g.poly([(68, 20), (106, 20), (150, 110), (104, 300), (66, 300)])
        adv = 650
    elif ch == "T":
        g.stem(330, head=False)
        g.arm(400, 770, 1000 - t / 2, -220)
        g.arm(420, 48, 1000 - t / 2, -220, side=-1)
        adv = 818
    elif ch == "U":
        g.stem(90, y0=330, foot=False)
        g.stem(700, t * 1.1, y0=330, foot=False)
        p, w = spline([(169, 400, T), (178, 230, T * .98), (270, 70, 122), (440, 18, 92), (620, 90, 84), (725, 240, t * 1.1), (742, 400, t * 1.1)])
        g.brush(p, w)
        adv = 880
    elif ch in "VW":
        def vee(x, last):
            g.diag(x + 330, -12, x + 60, 1000, T * 1.08)
            g.diag(x + 340, -12, x + 640, 1000, t * 1.14)
            g.serif(x + 60, x + 60 + T * 1.08, 1000, False, .3, (62, 52))
            if last:
                g.serif(x + 640, x + 640 + t * 1.14, 1000, False, -.3, (62, 66))
        vee(0, ch == "V")
        if ch == "W":
            vee(540, True)
        adv = 820 if ch == "V" else 1360
    elif ch == "X":
        g.diag(620, 0, 100, 1000, T * 1.12)
        g.diag(90, 0, 640, 1000, t * 1.16)
        g.serif(620, 620 + T * 1.12, 0, True, -.45, (50, 60))
        g.serif(100, 100 + T * 1.12, 1000, False, .45, (60, 50))
        g.serif(90, 90 + t * 1.16, 0, True, .45, (66, 66))
        g.serif(640, 640 + t * 1.16, 1000, False, -.45, (66, 66))
        adv = 860
    elif ch == "Y":
        g.stem(345, y1=520, head=False)
        g.diag(345, 440, 60, 1000, T * 1.06)
        g.diag(420, 440, 690, 1000, t * 1.16)
        g.serif(60, 60 + T * 1.06, 1000, False, .45, (60, 50))
        g.serif(690, 690 + t * 1.16, 1000, False, -.45, (62, 66))
        adv = 850
    elif ch == "Z":
        g.diag(70, 0, 540, 1000, T * 1.16)
        g.arm(560, 90, 1000 - t / 2, -210, side=-1)
        g.arm(150, 740, t / 2, 230)
        adv = 800
    elif ch == "&":
        p, w = spline([(880, 34, 96), (700, 120, T * .9), (470, 450, T), (320, 690, T * .92), (300, 860, 112), (420, 972, 70),
                       (545, 890, 96), (520, 740, 88), (380, 600, 66), (190, 450, 110), (110, 270, T), (190, 80, 130),
                       (390, 8, 82), (600, 90, 70), (760, 300, 62), (820, 470, 60)])
        g.brush(p, w)
        g.poly([(700, 500), (930, 500), (930, 462), (700, 462)])
        adv = 950
    elif ch in "-":
        g.bar(60, 380, 440, 96)
        adv = 440
    elif ch == ".":
        g.mask = ImageChops.lighter(g.mask, g.ellipse_mask(150, 80, 92, 92))
        adv = 300
    else:
        return None
    return g, adv


class Glyph:
    def __init__(self, img, left, top, adv):
        self.img, self.left, self.top, self.adv = img, left, top, adv


def serif_glyph(ch, cap, spacing):
    made = capital(ch, cap)
    if made is None:
        return None
    g, adv = made
    # Keep whole pixels: the pen origin and the baseline sit on a pixel edge.
    ox, oy = g.p(0, 0)
    pad_x, pad_y = math.ceil(ox / SCALE), math.ceil(oy / SCALE)
    big = Image.new("L", (g.size[0] + SCALE * 4, g.size[1] + SCALE * 4))
    big.paste(g.mask, (int(round(pad_x * SCALE - ox)), int(round(pad_y * SCALE - oy))))
    big = big.crop((0, 0, big.size[0] // SCALE * SCALE, big.size[1] // SCALE * SCALE))
    small = big.resize((big.size[0] // SCALE, big.size[1] // SCALE), Image.BOX)
    box = small.getbbox()
    return Glyph(small.crop(box), box[0] - pad_x, box[1] - pad_y, adv * cap / 1000.0 + spacing)


def sans_font(cap, axes):
    for tenth in range(80, 1600):
        f = ImageFont.truetype(a.font, tenth / 10.0)
        f.set_variation_by_axes(axes)
        if -f.getbbox("H", anchor="ls")[1] >= cap:
            return f
    raise SystemExit("no size for cap %d" % cap)


def sans_glyph(f, ch, spacing=0.0):
    adv = f.getlength(ch) + spacing
    if ch == " ":
        return Glyph(Image.new("L", (0, 0)), 0, 0, adv)
    asc, desc = f.getmetrics()
    canvas = Image.new("L", (int(adv) + 24 + asc, asc + desc + 16))
    ImageDraw.Draw(canvas).text((8, 8 + asc), ch, font=f, fill=255, anchor="ls")
    box = canvas.getbbox()
    return Glyph(canvas.crop(box), box[0] - 8, box[1] - 8 - asc, adv)


# Pairs of capitals that need less room, in 1/1000 cap height.
KERN = {"AV": -110, "VA": -110, "AT": -90, "TA": -90, "AY": -110, "YA": -110, "LT": -110, "LY": -110, "PA": -110, "FA": -90,
        "RT": -40, "RV": -50, "AW": -80, "WA": -80, "LV": -90, "TO": -40, "OV": -40, "VO": -40, "RY": -50, "AC": -40, "AG": -40,
        "VE": -20, "TR": -10, "AO": -40, "LO": -40, "KO": -40}


def main():
    fonts = []
    for name, cap, axes, what in (("kBody", 30, [600, 80], "row names and values"),
                                  ("kSmall", 23, [600, 82], "explanations, breadcrumb, footer"),
                                  ("kBig", 58, [600, 80], "the frame rate")):
        f = sans_font(cap, axes)
        only = "0123456789.- " if name == "kBig" else ""
        fonts.append((name, cap, what, [sans_glyph(f, ch if not only or ch in only else " ") for ch in CHARS], False))
    for name, cap, spacing, what in (("kTitle", 46, 3.0, "page title"), ("kLabel", 30, 2.4, "group names")):
        f = sans_font(cap, [700, 80])
        glyphs = []
        for ch in CHARS:
            g = serif_glyph(ch.upper() if ch.isalpha() else ch, cap, spacing)
            if ch == " ":
                g = Glyph(Image.new("L", (0, 0)), 0, 0, cap * .42 + spacing)
            glyphs.append(g or sans_glyph(f, ch, spacing))
        fonts.append((name, cap, what, glyphs, True))

    out = ["// Generated by tools/fonts/bake_vr_panel_fonts.py, do not edit.",
           "// kBody, kSmall, kBig and the digits and signs of kTitle and kLabel: Open Sans Condensed,",
           "// Copyright 2020 The Open Sans Project Authors (https://github.com/googlefonts/opensans),",
           "// SIL Open Font License 1.1, see docs/THIRD-PARTY-NOTICES.md.",
           "// The capitals of kTitle and kLabel are drawn by the script itself.",
           "#pragma once", "#include <cstdint>", "namespace hpvr::quest::vrfont {",
           "// left, top: offset of the bitmap from the pen on the baseline; advance: 1/16 pixel;",
           "// offset: first byte of the 4 bit coverage, low half first.",
           "struct Glyph { std::int16_t left,top,width,height,advance; std::uint32_t offset; };",
           "struct Font { const Glyph* glyphs; const std::uint8_t* bits; int cap; bool kerned; };",
           "inline constexpr int kFirstChar=32,kCharCount=95;"]
    for name, cap, what, glyphs, kerned in fonts:
        data = bytearray()
        rows = []
        for g in glyphs:
            px = list(g.img.tobytes()) if g.img.size[0] else []
            q = [(v * 15 + 127) // 255 for v in px]
            rows.append("{%d,%d,%d,%d,%d,%dU}" % (g.left, g.top, g.img.size[0], g.img.size[1], int(round(g.adv * 16)), len(data)))
            for i in range(0, len(q), 2):
                data.append(q[i] | (q[i + 1] if i + 1 < len(q) else 0) << 4)
        out.append("// %s: %s" % (name, what))
        out.append("inline constexpr Glyph %sGlyphs[kCharCount]{" % name)
        for i in range(0, len(rows), 5):
            out.append("    " + ",".join(rows[i:i + 5]) + ",")
        out.append("};")
        out.append("inline constexpr std::uint8_t %sBits[%d]{" % (name, len(data)))
        for i in range(0, len(data), 48):
            out.append("    " + ",".join(str(v) for v in data[i:i + 48]) + ",")
        out.append("};")
        out.append("inline constexpr Font %s{%sGlyphs,%sBits,%d,%s};" % (name, name, name, cap, "true" if kerned else "false"))
    out.append("// Pairs of serif capitals that stand closer, 1/1000 of the capital height.")
    out.append("struct KernPair { char left,right; std::int16_t amount; };")
    out.append("inline constexpr KernPair kKernPairs[]{" + ",".join("{'%s','%s',%d}" % (k[0], k[1], v) for k, v in KERN.items()) + "};")
    out.append("} // namespace hpvr::quest::vrfont")
    with open(a.out, "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", a.out, os.path.getsize(a.out), "bytes")

    if a.preview:
        samples = {"kBody": "RENDER SCALE  100%  Smooth, 90 deg/s 0123456789", "kSmall": "Hold the Menu button: the quick brown fox jumps",
                   "kBig": "72.0", "kTitle": "ABCDEFGHIJKLMNOPQRSTUVWXYZ&-.", "kLabel": "ABCDEFGHIJKLMNOPQRSTUVWXYZ&-."}
        lines = [(n, samples[n], g) for n, _, _, g, _ in fonts] + \
                [(n, s, g) for n, _, _, g, k in fonts if k for s in ("COMFORT & MOVEMENT  SPELLS & VOICE", "GRAPHICS PERFORMANCE STORY CONTROLS VR MENU")]
        img = Image.new("L", (1500, 90 * len(lines) + 20))
        y = 80
        for name, s, glyphs in lines:
            x = 20.0
            for i, ch in enumerate(s):
                g = glyphs[ord(ch) - 32]
                if g.img.size[0]:
                    img.paste(255, (int(round(x)) + g.left, y + g.top), g.img)
                x += g.adv
                if name in ("kTitle", "kLabel") and i + 1 < len(s):
                    x += KERN.get(s[i:i + 2], 0) * (46 if name == "kTitle" else 30) / 1000.0
            y += 90
        img.save(a.preview)


main()
