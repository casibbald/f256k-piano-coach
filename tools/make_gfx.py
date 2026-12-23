#!/usr/bin/env python3
"""Renders the Note Trainer's pictures from the Bravura music font into C tables.

    tools/make_gfx.py src/gen_gfx.h [--png build/gfx.png]        (needs Pillow: make venv)

src/gen_gfx.h is kept in the repository, so building the program does not need this;
run it ("make gfx") after changing a size here.  Bravura is (c) Steinberg, under the SIL
Open Font License (tools/fonts/Bravura-LICENSE.txt).

One staff space is UNIT pixels.  A pixel is 0 (see-through) or a shade 1..15 from nearly
paper to full ink, so edges are smooth: the program sets up colours 1..15 as that ramp.
STAFF is the staff lines' own colour.

  whole, half, black   24 x 24 sprites: noteheads, centre at (12, 12)
  stem_up, stem_down, flag_up, flag_down   32 x 32 sprites: the stem that goes with a
                       head, alone or with an eighth note's flag; the stem is column STEM
  ledger               24 x 24 sprite: a ledger line in row 12
  treble, bass         the clefs with the staff lines behind them, for the bitmap
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

UNIT = 10
SS = 16                # samples a pixel, each way
STAFF = 16             # colour of a staff line
PAPER = 18             # the paper, where the notation must not show through
STEM = 2               # column of the stem in its sprite
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts", "Bravura.otf")
WHOLE, HALF, BLACK, G_CLEF, F_CLEF, FLAG_UP, FLAG_DOWN = (
    "\ue0a2", "\ue0a3", "\ue0a4", "\ue050", "\ue062", "\ue240", "\ue241")

font = ImageFont.truetype(FONT, 4 * UNIT * SS)      # a music font's em is four staff spaces


def shades(width, height, glyph, x, y, centred=False):
    """The glyph with its origin at (x, y), in pixels, as rows of 0..15."""
    big = Image.new("L", (width * SS, height * SS), 0)
    if centred:
        left, _, right, _ = font.getbbox(glyph, anchor="ls")
        x -= (left + right) / 2 / SS
    ImageDraw.Draw(big).text((round(x * SS), round(y * SS)), glyph, fill=255, font=font, anchor="ls")
    small = big.resize((width, height), Image.BOX)
    rows = [[small.getpixel((i, j)) for i in range(width)] for j in range(height)]
    return [[0 if v < 26 else max(1, min(15, round(v * 15 / 255))) for v in row] for row in rows]


def head(glyph):
    return shades(24, 24, glyph, 12.5, 12.5, centred=True)


def stem(up, flag, glyph=None):
    rows = shades(32, 32, glyph or (FLAG_UP if up else FLAG_DOWN), STEM, 0 if up else 32) if flag else [[0] * 32 for _ in range(32)]
    for row in rows:
        row[STEM] = 15
        side = STEM + 1 if up else STEM - 1             # a little over one pixel wide, on the side away from the head
        row[side] = max(row[side], 5)
    return rows


def ledger():
    return [[STAFF if y == 12 and 2 <= x <= 22 else 0 for x in range(24)] for y in range(24)]


def clef(glyph, width, top, below, line):
    """`top` rows above the staff, `below` under it; `line` is the staff line (0 = top) of the glyph's origin."""
    rows = shades(width, top + 4 * UNIT + 1 + below, glyph, 1, top + line * UNIT + 0.5)
    for k in range(5):
        row = rows[top + k * UNIT]
        for x in range(width):
            if row[x] < 9:
                row[x] = STAFF
    return [[v or PAPER for v in row] for row in rows]      # opaque: in Pieces the notes go by behind the clefs


def star(filled):
    big = Image.new("L", (24 * SS, 24 * SS), 0)
    points = [(12 * SS + r * SS * math.sin(i * math.pi / 5), 12.8 * SS - r * SS * math.cos(i * math.pi / 5))
              for i, r in enumerate([11.5, 4.8] * 5)]
    ImageDraw.Draw(big).polygon(points, fill=255 if filled else 40)
    small = big.resize((24, 24), Image.BOX)
    return [[min(15, (small.getpixel((i, j)) * 15 + 127) // 255) for i in range(24)] for j in range(24)]


# What became of a note in Tempo, shown above it: on time, early, late, missed.
MARKS = [[[15 * int(c == "#") for c in row] for row in mark.split()] for mark in (
    "........ .......# ......## #....##. ##..##.. .####... ..##.... ........",
    "...#.... ..##.... .####### ######## .####### ..##.... ...#.... ........",
    "....#... ....##.. #######. ######## #######. ....##.. ....#... ........",
    "##....## .##..##. ..####.. ...##... ..####.. .##..##. ##....## ........")]

# C D E F G A B, the sharp sign and the flat, 5 x 7: the names on the keys and under the notes.
LETTERS = [[[int(c == "#") for c in row] for row in letter.split()] for letter in (
    ".###. #...# #.... #.... #.... #...# .###.", "####. #...# #...# #...# #...# #...# ####.",
    "##### #.... #.... ####. #.... #.... #####", "##### #.... #.... ####. #.... #.... #....",
    ".###. #...# #.... #.### #...# #...# .###.", ".###. #...# #...# ##### #...# #...# #...#",
    "####. #...# #...# ####. #...# #...# ####.", ".#.#. .#.#. ##### .#.#. ##### .#.#. .#.#.",
    "#.... #.... #.##. ##..# #...# ##..# #.##.")]

TREBLE_TOP, BASS_TOP = 16, 1
FAR = 0x070000                   # after the tiles of a piece: the program's own 40 KB are for code

PICTURES = [
    ("whole", head(WHOLE)), ("half", head(HALF)), ("black", head(BLACK)),
    ("stem_up", stem(True, False)), ("stem_down", stem(False, False)),
    ("flag_up", stem(True, True)), ("flag_down", stem(False, True)), ("ledger", ledger()),
    ("treble", clef(G_CLEF, 29, TREBLE_TOP, 17, 3)), ("bass", clef(F_CLEF, 30, BASS_TOP, 1, 1)),
    ("star", star(True)), ("star_off", star(False)), ("marks", [row for mark in MARKS for row in mark]),
]


def table(name, rows):
    out = [f"/* {name}: {len(rows[0])} x {len(rows)} */",
           f"#define GFX_{name.upper()}_W {len(rows[0])}", f"#define GFX_{name.upper()}_H {len(rows)}",
           f"static const uint8_t gfx_{name}[] = {{"]
    return "\n".join(out + ["\t" + ",".join(map(str, row)) + "," for row in rows] + ["};"]) + "\n"


def far(pictures):
    """The big pictures: a file that is loaded at FAR, and where in it each one is."""
    data, defines = bytearray(), [f"#define GFX_FAR 0x{FAR:06x}ul   /* src/gen_gfx.bin is loaded here, with the program */"]
    for name, rows in pictures:
        up = name.upper()
        defines += [f"#define GFX_{up} 0x{FAR + len(data):06x}ul", f"#define GFX_{up}_W {len(rows[0])}", f"#define GFX_{up}_H {len(rows)}"]
        for row in rows:
            data += bytes(row)
    return bytes(data), "\n".join(defines) + "\n"


def preview(path):
    """The pictures put together as the program does it, three times life size."""
    paper, ink, line = (0xf2, 0xee, 0xe0), (0x18, 0x18, 0x30), (0x58, 0x58, 0x68)
    im = Image.new("RGB", (320, 180), paper)
    pics = dict(PICTURES)

    def put(name, x, y):
        for j, row in enumerate(pics[name]):
            for i, v in enumerate(row):
                if v and 0 <= x + i < 320 and 0 <= y + j < 180:
                    im.putpixel((x + i, y + j), line if v == STAFF else paper if v == PAPER else tuple(p + (q - p) * v // 15 for p, q in zip(paper, ink)))
    for base in (72, 152):
        for k in range(5):
            for x in range(8, 312):
                im.putpixel((x, base - k * UNIT), line)
    put("treble", 12, 72 - 4 * UNIT - TREBLE_TOP)
    put("bass", 12, 152 - 4 * UNIT - BASS_TOP)
    for n, (base, step, name, tail) in enumerate([
            (72, -2, "black", "flag"), (72, 1, "black", "stem"), (72, 2, "half", "stem"), (72, 5, "whole", None), (72, 6, "black", "flag"),
            (72, 7, "half", "stem"), (152, 0, "black", "stem"), (152, 3, "black", "flag"), (152, 5, "black", "stem")]):
        x, y = 75 + n * 27, base - step * UNIT // 2
        if step == -2:
            put("ledger", x - 12, y - 12)
        if tail:
            put(tail + ("_up" if step < 4 else "_down"), x + 3 if step < 4 else x - 7, y - 34 if step < 4 else y + 3)
        put(name, x - 12, y - 12)
    im.resize((960, 540), Image.NEAREST).save(path)


def main():
    if len(sys.argv) not in (2, 4) or (len(sys.argv) == 4 and sys.argv[2] != "--png"):
        sys.exit("usage: make_gfx.py src/gen_gfx.h [--png build/gfx.png]")
    data, defines = far(PICTURES)
    with open(os.path.splitext(sys.argv[1])[0] + ".bin", "wb") as fh:
        fh.write(data)
    with open(sys.argv[1], "w") as fh:
        fh.write("/* Written by tools/make_gfx.py (make gfx) from the Bravura font - do not edit. */\n"
                 "#ifndef PC_GEN_GFX_H\n#define PC_GEN_GFX_H\n\n"
                 f"#define GFX_UNIT {UNIT}        /* pixels between two staff lines */\n"
                 f"#define GFX_SHADES 15      /* colours 1..15 run from nearly paper to ink */\n"
                 f"#define GFX_STAFF {STAFF}       /* the staff lines' colour */\n"
                 f"#define GFX_PAPER {PAPER}       /* the paper's */\n"
                 f"#define GFX_TREBLE_TOP {TREBLE_TOP}  /* row of the clef's picture that goes on the top line */\n"
                 f"#define GFX_BASS_TOP {BASS_TOP}\n\n")
        fh.write(defines + "\n" + table("letters", [row for letter in LETTERS for row in letter]) + "\n#endif\n")
    if len(sys.argv) == 4:
        preview(sys.argv[3])


if __name__ == "__main__":
    main()
