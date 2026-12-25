#!/usr/bin/env python3
"""Turn a piece of music into the file the program plays from (.pcs).

    tools/convert.py songs/ode.notes build/sd/ode.pcs [--png strip.png] [--midi out.mid]
    tools/convert.py songs/something.mid    build/sd/x.pcs          (with songs/something.json)

In: a Standard MIDI File (type 0 or 1), or this project's own .notes text.  Title,
composer, source and licence are required: from the .notes header, or for a MIDI file
from a .json of the same name.  Hands: two tracks (or channels) with notes are right and
left; otherwise notes from middle C up are the right hand's (--split to change that).

Out, little-endian:
    "PCS4"; ticks a quarter u16 (96); pixels a quarter u16; tempo u32 (us a quarter);
    end tick u16; ticks a bar u16; events u16; map columns u16; tiles u16;
    strip x of tick 0 u16; ticks a beat u16; sharps (flats: below 0) i8;
    level u8; pixels u16 of the margin's width; pages u16; title 32 bytes; composer 32 bytes
    events: tick u16, length u16, pitch u8, hand u8 (1 right, 2 left), by tick
    map: for each page 15 rows of `columns` entries u16; tile 0 is empty.  A page starts
        224 columns after the one before
    names: a second map of the same size, the letter under every note
    tiles: 256 bytes each, 16 x 16 pixels in make_gfx.py's colours
    margin: the picture that stays at the left: clefs and key signature, 174 rows

The .notes header also takes level (1 = first pieces, 2 = easy, 3 = getting there), key (sharps, or flats
below 0; black keys are then written as flats) and spacing (pixels a quarter; 48, or 96
where there are sixteenths).

The notation is drawn as one long strip, 240 pixels high, in which a note's place is its
time; the program only scrolls it.
"""
import argparse
import json
import os
import struct
import sys

import make_gfx as gfx

PPQ = 96
TREBLE, BASS = 114, 194          # rows of the staves' bottom lines: PIECE_* in src/f256k_piece.c are the same
LEAD = 128                       # strip x of tick 0
ROWS, TILE, MAX_TILES, MAX_EVENTS, MAX_COLUMNS = 15, 16, 1024, 600, 696
PAGE, PAGE_STEP = 248, 224       # tile maps wider than 255 are not shown: a longer strip is cut into pages that overlap
RIGHT, LEFT = 1, 2
LETTER = [0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6]
BLACK = [0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0]
FLAT_LETTER = [0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6]
KEY_LETTERS = [3, 0, 4, 1, 5, 2, 6]                          # F C G D A E B: the order sharps come in
KEY_STEPS = {1: [8, 5, 9, 6, 3, 7, 4], -1: [4, 7, 3, 6, 2, 5, 1]}      # on the treble staff; two lower on the bass
MARGIN_Y, MARGIN_H, MARGIN_W = 49, 174, 52                   # under the keyboard; as wide as the clefs need
ACCIDENTAL = {1: "\ue262", 0: "\ue261", -1: "\ue260"}
VALUES = [(384, "w", 0), (288, "h", 1), (192, "h", 0), (144, "q", 1), (96, "q", 0), (72, "e", 1), (48, "e", 0),
          (24, "s", 0)]
RESTS = {"w": "\ue4e3", "h": "\ue4e4", "q": "\ue4e5", "e": "\ue4e6", "s": "\ue4e7"}


class Bad(Exception):
    pass


# ---- reading ----

def pitch_of(name):
    n = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}[name[0]]
    rest = name[1:]
    while rest[0] in "#b":
        n += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    return n + 12 * (int(rest) + 1)


def read_notes(text):
    meta, events, at = {}, [], {RIGHT: 0, LEFT: 0}
    for number, line in enumerate(text.splitlines(), 1):
        line = line.split("#")[0].strip() if line.lstrip().startswith("#") else line.strip()
        if not line:
            continue
        name, _, rest = line.partition(":")
        if name not in ("R", "L"):
            meta[name.strip()] = rest.strip()
            continue
        beats, unit = map(int, meta["meter"].split("/"))
        hand = RIGHT if name == "R" else LEFT
        for bar in rest.split("|"):
            start = at[hand]
            for token in bar.split():
                what, _, length = token.partition(":")
                ticks = round(float(length) * PPQ)
                if what != "r":
                    for p in what.split("+"):
                        events.append((at[hand], ticks, pitch_of(p), hand))
                at[hand] += ticks
            if at[hand] - start != beats * PPQ * 4 // unit:
                raise Bad(f"line {number}: a bar of {(at[hand] - start) / PPQ} quarters, not {beats * 4 / unit:g}: {bar.strip()}")
    if at[RIGHT] != at[LEFT] and at[LEFT]:
        raise Bad(f"the hands do not end together: {at[RIGHT] / PPQ} and {at[LEFT] / PPQ} beats")
    beats, unit = map(int, meta["meter"].split("/"))
    return meta, dict(events=events, tempo=round(60e6 / float(meta["tempo"])), bar=beats * PPQ * 4 // unit,
                      meter=(beats, unit), key=int(meta.get("key", 0)))


def read_midi(data, split=60):
    if data[:4] != b"MThd":
        raise Bad("not a MIDI file")
    fmt, count, division = struct.unpack(">HHH", data[8:14])
    if fmt > 1 or division & 0x8000:
        raise Bad("only type 0 and 1 files with ticks a quarter are read")
    p, notes, tempo, meter, key = 8 + struct.unpack(">I", data[4:8])[0], [], None, (4, 4), 0
    for track in range(count):
        size, = struct.unpack(">I", data[p + 4:p + 8])
        q, end, now, status, down = p + 8, p + 8 + size, 0, 0, {}
        p = end

        def varlen():
            nonlocal q
            v = 0
            while True:
                b = data[q]
                q += 1
                v = v << 7 | b & 127
                if b < 128:
                    return v
        while q < end:
            now += varlen()
            if data[q] >= 0x80:
                status = data[q]
                q += 1
            if status == 0xff:
                kind = data[q]
                q += 1
                n = varlen()
                body = data[q:q + n]
                q += n
                if kind == 0x51 and tempo is None:
                    tempo = int.from_bytes(body, "big")
                elif kind == 0x58 and now == 0:
                    meter = (body[0], 1 << body[1])
                elif kind == 0x59 and now == 0:
                    key = body[0] - 256 if body[0] > 127 else body[0]
            elif status in (0xf0, 0xf7):
                q += varlen()
            elif status >> 4 in (0xc, 0xd):
                q += 1
            else:
                a, b = data[q], data[q + 1]
                q += 2
                who = (status & 15, a)
                if status >> 4 == 9 and b:
                    down.setdefault(who, []).append(now)
                elif status >> 4 in (8, 9) and down.get(who):
                    notes.append((down[who].pop(0), now, a, (track, status & 15)))
    notes = [n for n in notes if n[3][1] != 9]               # not the drums
    parts = sorted({n[3] for n in notes}, key=lambda k: -sum(n[2] for n in notes if n[3] == k) / sum(n[3] == k for n in notes))
    if len(parts) > 2:
        raise Bad(f"{len(parts)} parts have notes; a piano piece has two")

    def grid(t):
        return round(t * PPQ / division / 12) * 12           # to a thirty-second note

    events = [(grid(s), max(24, grid(e) - grid(s)), a,
               (RIGHT if part == parts[0] else LEFT) if len(parts) == 2 else RIGHT if a >= split else LEFT)
              for s, e, a, part in notes]
    return dict(events=events, tempo=tempo or 500000, bar=meter[0] * PPQ * 4 // meter[1], meter=meter, key=key)


def write_midi(song):
    def varlen(v):
        out = [v & 127]
        while v > 127:
            v >>= 7
            out.insert(0, v & 127 | 128)
        return bytes(out)

    def track(items):
        out, now = b"", 0
        for t, body in sorted(items):
            out += varlen(t - now) + body
            now = t
        out += b"\0\xff\x2f\0"
        return b"MTrk" + struct.pack(">I", len(out)) + out
    beats, unit = song["meter"]
    head = [(0, b"\xff\x51\x03" + song["tempo"].to_bytes(3, "big")),
            (0, bytes([0xff, 0x58, 4, beats, unit.bit_length() - 1, 24, 8])), (0, bytes([0xff, 0x59, 2, song["key"] & 255, 0]))]
    tracks = [track(head)]
    for hand, channel in ((RIGHT, 0), (LEFT, 1)):
        items = []
        for t, n, p, h in song["events"]:
            if h == hand:
                items += [(t, bytes([0x90 | channel, p, 80])), (t + n, bytes([0x80 | channel, p, 0]))]
        tracks.append(track(items))
    return b"MThd" + struct.pack(">IHHH", 6, 1, len(tracks), PPQ) + b"".join(tracks)


# ---- drawing ----

def split_value(ticks):
    """A length as note values that add up to it, longest first."""
    out = []
    while ticks > 0:
        for v in VALUES:
            if v[0] <= ticks:
                out.append(v)
                ticks -= v[0]
                break
        else:
            out.append(VALUES[-1])                           # shorter than a sixteenth: drawn as one
            break
    return out


def split_rest(at, ticks):
    """The rests that fill `ticks` from `at` ticks into the bar: each on a multiple of itself, none dotted."""
    out = []
    while ticks >= 24:
        v = next((v for v, _, dot in VALUES if not dot and v <= ticks and at % v == 0), 24)
        out.append((v, next(k for t, k, _ in VALUES if t == v)))
        at += v
        ticks -= v
    return out


def spell(pitch, key):
    """The letter (0 = C) and 1, 0 or -1 for sharp, natural, flat."""
    if key < 0:
        return FLAT_LETTER[pitch % 12], -BLACK[pitch % 12]
    return LETTER[pitch % 12], BLACK[pitch % 12]


def in_key(letter, key):
    return (key > 0) - (key < 0) if letter in (KEY_LETTERS[:key] if key > 0 else KEY_LETTERS[::-1][:-key]) else 0


class Strip:
    def __init__(self, width):
        self.w = width
        self.rows = [bytearray(width) for _ in range(ROWS * TILE)]

    def put(self, rows, x, y):
        for j, row in enumerate(rows):
            if not 0 <= y + j < len(self.rows):
                if any(row):
                    raise Bad("a note is too high or low for the staves (C2 to C6 fits)")
                continue
            line = self.rows[y + j]
            for i, v in enumerate(row):
                if v and 0 <= x + i < self.w:
                    old = line[x + i]
                    if old == gfx.STAFF and v < 8:
                        continue                             # a faint edge does not rub out a staff line
                    line[x + i] = v if old == gfx.STAFF or v == gfx.STAFF and not old else max(v, old) if old else v

    def rect(self, x, y, w, h, v):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.rows[j][i] = v


def step_of(pitch, hand, key):
    return pitch // 12 * 7 + spell(pitch, key)[0] - (37 if hand == RIGHT else 25)


GLYPHS = {}


def glyph(code):
    if code not in GLYPHS:
        GLYPHS[code] = gfx.shades(28, 60, code, 14.5, 30.5, centred=True)
    return GLYPHS[code]


def margin(key):
    """What stays at the left while the notes go by behind it: opaque."""
    w = MARGIN_W + 8 * abs(key)
    s = Strip(w)
    for base, picture_, top, lower in ((TREBLE, "treble", gfx.TREBLE_TOP, 0), (BASS, "bass", gfx.BASS_TOP, 2)):
        for k in range(5):
            s.rect(8, base - k * gfx.UNIT, w - 8, 1, gfx.STAFF)
        s.put(PIC[picture_], 12, base - 4 * gfx.UNIT - top)
        sign = 1 if key > 0 else -1
        for n in range(abs(key)):
            s.put(glyph(ACCIDENTAL[sign]), 48 + 8 * n - 14, base - (KEY_STEPS[sign][n] - lower) * gfx.UNIT // 2 - 30)
    s.rect(8, TREBLE - 4 * gfx.UNIT, 1, BASS - TREBLE + 4 * gfx.UNIT + 1, gfx.STAFF)
    return w, bytes(v or gfx.PAPER for row in s.rows[MARGIN_Y:MARGIN_Y + MARGIN_H] for v in row)


def engrave(song, ppx):
    events, bar, key = song["events"], song["bar"], song["key"]
    beam_ticks = bar if song["meter"][1] == 8 and song["meter"][0] == 3 else 144 if song["meter"][1] == 8 else PPQ
    end = max(t + n for t, n, _, _ in events)
    end = -(-end // bar) * bar

    def x_of(t):
        return LEAD + t * ppx // PPQ
    s = Strip(-(-(x_of(end) + 340) // TILE) * TILE)
    stop = x_of(end) - 8
    for base in (TREBLE, BASS):
        for k in range(5):
            s.rect(0, base - k * gfx.UNIT, stop, 1, gfx.STAFF)
    for n in range(1, end // bar):
        s.rect(x_of(n * bar) - 14, TREBLE - 4 * gfx.UNIT, 1, BASS - TREBLE + 4 * gfx.UNIT + 1, gfx.STAFF)
    s.rect(stop - 7, TREBLE - 4 * gfx.UNIT, 1, BASS - TREBLE + 4 * gfx.UNIT + 1, gfx.STAFF)
    s.rect(stop - 3, TREBLE - 4 * gfx.UNIT, 3, BASS - TREBLE + 4 * gfx.UNIT + 1, 15)
    for base in (TREBLE, BASS):
        for number, up in zip(song["meter"], (30, 10)):
            s.put(glyph(chr(0xe080 + number)), LEAD - 30 - 14, base - up - 30)
    heads = 0
    for hand, base in ((RIGHT, TREBLE), (LEFT, BASS)):
        chords = {}
        for t, n, p, h in events:
            if h == hand:
                chords.setdefault(t, []).append((n, p))
        beams = song.setdefault("beams", {})                # where a beam is under the notes
        free, state, drawn = 0, {}, []       # where the last chord ended; the accidentals in force in each bar
        for t in sorted(chords) + [end]:
            while t - free >= 24:                            # rests, bar by bar
                room = min(t, (free // bar + 1) * bar) - free
                if room == bar:
                    s.put(glyph(RESTS["w"]), x_of(free) + (bar * ppx // PPQ - 28) // 2 - 14, base - 30 - 30)
                    free += bar
                    continue
                for ticks, kind in split_rest(free % bar, room):
                    s.put(glyph(RESTS[kind]), x_of(free) - 14, base - (30 if kind == "w" else 20) - 30)
                    free += ticks
            if t == end:
                break
            length = min(n for n, _ in chords[t])
            pitches = sorted(p for _, p in chords[t])
            at = t
            while at < t + length:                           # a note over a bar line is drawn again in the next bar, tied
                room = min(t + length, (at // bar + 1) * bar) - at
                for ticks, kind, dot in split_value(room):
                    notes = [(step_of(p, hand, key), *spell(p, key)) for p in pitches]
                    signs = []
                    for step, letter, alter in notes:
                        now = state.setdefault((at // bar, step), in_key(letter, key))
                        signs.append(alter if alter != now and at == t else None)
                        if at == t:
                            state[at // bar, step] = alter
                    drawn.append((at, ticks, x_of(at), [n[0] for n in notes], signs, kind, dot))
                    if at > t:
                        tie(s, x_of(at - last), x_of(at), base - notes[0][0] * gfx.UNIT // 2 + 8)
                    last = ticks
                    at += ticks
            free = t + max(n for n, _ in chords[t])
        group = []
        for item in drawn + [None]:                          # notes with flags that follow each other within a beat share a beam
            if group and (item is None or item[5] not in "es" or item[0] != group[-1][0] + group[-1][1]
                          or item[0] // bar != group[0][0] // bar or item[0] % bar // beam_ticks != group[0][0] % bar // beam_ticks):
                for beamed, y in zip(group, draw_group(s, base, group)):
                    beams[beamed[0], hand] = y
                group = []
            if item is None:
                break
            draw_heads(s, base, *item[2:])
            heads += len(item[3])
            if item[5] in "es":
                group.append(item)
            elif item[5] != "w":
                draw_stem(s, base, *item[2:4], item[5])
    song["drawn"] = heads
    return s, end


def tie(s, x0, x1, y):
    for x in range(x0 + 5, x1 - 4):
        u = (x - x0 - 5) / max(1, x1 - x0 - 10)
        s.rows[int(y + 4 * 4 * u * (1 - u))][x] = 12


def draw_heads(s, base, x, steps, signs, kind, dot):
    for step, sign in zip(steps, signs):
        y = base - step * gfx.UNIT // 2
        for k in list(range(-2, step - 1, -2)) + list(range(10, step + 1, 2)):
            s.put(PIC["ledger"], x - 12, base - k * gfx.UNIT // 2 - 12)
        s.put(PIC[{"w": "whole", "h": "half"}.get(kind, "black")], x - 12, y - 12)
        if sign is not None:
            s.put(glyph(ACCIDENTAL[sign]), x - 14 - 14, y - 30)
        if dot:
            s.put(glyph("\ue1e7"), x + 11 - 14, y - 30 - (5 if step % 2 == 0 else 0))


def draw_stem(s, base, x, steps, kind):
    up = steps[0] + steps[-1] < 8
    far = base - (steps[-1] if up else steps[0]) * gfx.UNIT // 2
    near = base - (steps[0] if up else steps[-1]) * gfx.UNIT // 2
    picture_ = FLAGS_16[up] if kind == "s" else PIC[("flag" if kind == "e" else "stem") + ("_up" if up else "_down")]
    s.put(picture_, x + 3 if up else x - 7, far - 34 if up else far + 3)
    for y in range(min(far, near), max(far, near)):          # the stem between the notes of a chord
        s.rows[y][x + 5 if up else x - 5] = 15


def draw_group(s, base, group):
    """Eighths and sixteenths: one alone has flags, more have a beam."""
    if len(group) == 1:
        draw_stem(s, base, *group[0][2:4], group[0][5])
        return []
    ys = [[base - step * gfx.UNIT // 2 for step in item[3]] for item in group]        # low to high in pitch: y falls
    up = sum(4 - (item[3][0] + item[3][-1]) / 2 for item in group) > 0
    side = 5 if up else -5
    xs = [item[2] + side for item in group]
    tips = [y[-1] - 30 if up else y[0] + 30 for y in ys]     # where each stem would end by itself
    slope = max(-8, min(8, tips[-1] - tips[0])) / (xs[-1] - xs[0])
    offsets = [tip - slope * (x - xs[0]) for tip, x in zip(tips, xs)]
    start = min(offsets) if up else max(offsets)             # no stem shorter than it would be

    def at(x):
        return start + slope * (x - xs[0])

    def beam(x0, x1, inward):
        for x in range(x0, x1 + 1):
            top = at(x) + (inward if up else -inward) - (0 if up else 4)
            for y in range(int(top), int(top) + 6):
                cover = min(y + 1, top + 4) - max(y, top)
                if cover > 0:
                    s.rows[y][x] = max(s.rows[y][x] if s.rows[y][x] < 16 else 0, round(15 * cover)) or s.rows[y][x]
    for x, y in zip(xs, ys):
        a, b = (round(at(x)), y[0]) if up else (y[-1], round(at(x)))
        for j in range(a, b):
            s.rows[j][x] = 15
            edge = x + (1 if up else -1)
            if s.rows[j][edge] < 5:
                s.rows[j][edge] = 5
    beam(xs[0], xs[-1], 0)
    short = [item[5] == "s" for item in group]
    for i, is_short in enumerate(short):
        if is_short and i + 1 < len(short) and short[i + 1]:
            beam(xs[i], xs[i + 1], 6)
        elif is_short and not (i and short[i - 1]):          # alone among eighths: a stub
            beam(xs[i] - 7, xs[i], 6) if i else beam(xs[i], xs[i] + 7, 6)
    return [] if up else [round(at(x)) for x in xs]


FLAGS_16 = {True: gfx.stem(True, True, "\ue242"), False: gfx.stem(False, True, "\ue243")}
PIC = dict(gfx.PICTURES)
NAME_COLOUR = {RIGHT: 21, LEFT: 22}      # G_NAME_* in src/f256k_piece.c


def names(song, width, ppx):
    """The letter of every note, straight below it: clear of the staff, or of the note when that is lower."""
    s, chords = Strip(width), {}
    for t, _, p, hand in song["events"]:
        chords.setdefault((t, hand), []).append(p)
    for (t, hand), pitches in chords.items():
        base = TREBLE if hand == RIGHT else BASS
        low = base - step_of(min(pitches), hand, song["key"]) * gfx.UNIT // 2
        y = max(base + (18 if hand == RIGHT else 9), low + 8)
        y = min(max(y, song["beams"].get((t, hand), 0) + 3), 224 - 8 * len(pitches))         # (the program has text below that)
        for p in sorted(pitches, reverse=True):              # a chord's letters one under the other, as its notes are
            letter, alter = spell(p, song["key"])
            signs = [gfx.LETTERS[letter]] + ([gfx.LETTERS[7 if alter > 0 else 8]] if alter else [])
            x = LEAD + t * ppx // PPQ - (2 if len(signs) == 1 else 5)
            for sign in signs:
                s.put([[v * NAME_COLOUR[hand] for v in row] for row in sign], x, y)
                x += 6
            y += 8
    return s


def tiles_of(*strips):
    """Both maps, page by page and one after the other, over one set of tiles.  The first is on paper, not see-through: what is
    behind it is black, for televisions (src/f256k_main.c)."""
    paper = bytes([gfx.PAPER]) + bytes(range(1, 256))
    columns = strips[0].w // TILE
    pages = 1 if columns <= PAGE else -(-(columns - PAGE) // PAGE_STEP) + 1
    width = columns if pages == 1 else PAGE
    tiles, number, grid = [bytes(256)], {bytes(256): 0}, []
    for s, page, row in [(s, page, row) for s in strips for page in range(pages) for row in range(ROWS)]:
        for col in range(page * PAGE_STEP, page * PAGE_STEP + width):
            t = b"".join(bytes(s.rows[row * TILE + j][col * TILE:(col + 1) * TILE].ljust(TILE, b"\0")) for j in range(TILE))
            if s is strips[0]:
                t = t.translate(paper)
            if t not in number:
                number[t] = len(tiles)
                tiles.append(t)
            grid.append(number[t])
    if len(tiles) > MAX_TILES:
        raise Bad(f"{len(tiles)} different tiles; {MAX_TILES} fit")
    return tiles, grid, width, pages


def convert(meta, song, ppx=0):
    ppx = ppx or int(meta.get("spacing", 96 if any(n < 48 for _, n, _, _ in song["events"]) else 48))
    for field in ("title", "composer", "source", "licence"):
        if not meta.get(field):
            raise Bad(f"no {field}: every piece says what it is, where it is from and under which licence")
    events = sorted(song["events"], key=lambda e: (e[0], e[3], e[2]))
    if not 0 < len(events) <= MAX_EVENTS:
        raise Bad(f"{len(events)} notes; 1 to {MAX_EVENTS} fit")
    if not all(36 <= p <= 96 for _, _, p, _ in events):
        raise Bad("a note is too high or low for a 61-key keyboard (C2 to C7)")
    if abs(song["key"]) > 4:
        raise Bad("more than four sharps or flats")
    song = dict(song, events=events)
    beats, unit = song["meter"]
    beat = 144 if unit == 8 and beats in (6, 9) else PPQ * 4 // unit
    strip, end = engrave(song, ppx)
    if strip.w // TILE > MAX_COLUMNS:
        raise Bad("too long")
    if end > 0xffff:
        raise Bad("too long")
    under = names(song, strip.w, ppx)
    tiles, grid, width, pages = tiles_of(strip, under)

    def name(text):
        return text.encode("ascii", "replace")[:31].ljust(32, b"\0")
    margin_w, margin_picture = margin(song["key"])
    out = b"PCS4" + struct.pack("<HHIHHHHHHHbBHH", PPQ, ppx, song["tempo"], end, song["bar"], len(events), width, len(tiles), LEAD,
                                beat, song["key"], int(meta.get("level", 2)), margin_w, pages)
    out += name(meta["title"]) + name(meta["composer"])
    out += b"".join(struct.pack("<HHBB", *e) for e in events)
    out += struct.pack(f"<{len(grid)}H", *grid) + b"".join(tiles) + margin_picture
    return out, strip, dict(events=len(events), tiles=len(tiles), columns=strip.w // TILE, bars=end // song["bar"])


def picture(strip, path):
    from PIL import Image
    paper, ink, line = (0xf2, 0xee, 0xe0), (0x18, 0x18, 0x30), (0x58, 0x58, 0x68)
    colours = [paper] + [tuple(p + (q - p) * v // 15 for p, q in zip(paper, ink)) for v in range(1, 16)] + [line]
    im = Image.new("P", (strip.w, len(strip.rows)))
    im.putpalette([c for rgb in colours for c in rgb])
    im.putdata([v for row in strip.rows for v in row])
    im.save(path)


def load(path, split=60):
    with open(path, "rb") as fh:
        data = fh.read()
    if path.endswith(".notes"):
        return read_notes(data.decode())
    record = os.path.splitext(path)[0] + ".json"
    if not os.path.exists(record):
        raise Bad(f"{record} is missing: title, composer, source and licence go there")
    with open(record, encoding="utf-8") as fh:
        return json.load(fh), read_midi(data, split)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("source")
    a.add_argument("out")
    a.add_argument("--split", type=int, default=60)
    a.add_argument("--png")
    a.add_argument("--midi")
    a = a.parse_args()
    try:
        meta, song = load(a.source, a.split)
        data, strip, facts = convert(meta, song)
    except Bad as e:
        sys.exit(f"{a.source}: {e}")
    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    with open(a.out, "wb") as fh:
        fh.write(data)
    if a.png:
        picture(strip, a.png)
    if a.midi:
        with open(a.midi, "wb") as fh:
            fh.write(write_midi(song))
    print(f"{a.out}: {meta['title']}, " + ", ".join(f"{v} {k}" for k, v in facts.items()) + f", {len(data)} bytes")


if __name__ == "__main__":
    main()
