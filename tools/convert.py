#!/usr/bin/env python3
"""Turn a piece of music into the file the program plays from (.pcs).

    tools/convert.py songs/ode-to-joy.notes build/sd/ode.pcs [--png strip.png] [--midi out.mid]
    tools/convert.py songs/something.mid    build/sd/x.pcs          (with songs/something.json)

In: a Standard MIDI File (type 0 or 1), or this project's own .notes text.  Title,
composer, source and licence are required: from the .notes header, or for a MIDI file
from a .json of the same name.  Hands: two tracks (or channels) with notes are right and
left; otherwise notes from middle C up are the right hand's (--split to change that).

Out, little-endian:
    "PCS2"; ticks a quarter u16 (96); pixels a quarter u16; tempo u32 (us a quarter);
    end tick u16; ticks a bar u16; events u16; map columns u16; tiles u16;
    strip x of tick 0 u16; title 32 bytes; composer 32 bytes
    events: tick u16, length u16, pitch u8, hand u8 (1 right, 2 left), by tick
    map: 15 rows of `columns` entries u16; tile 0 is empty
    names: a second map of the same size, the letter under every note
    tiles: 256 bytes each, 16 x 16 pixels in make_gfx.py's colours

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
ROWS, TILE, MAX_TILES, MAX_EVENTS, MAX_COLUMNS = 15, 16, 1024, 600, 819
RIGHT, LEFT = 1, 2
LETTER = [0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6]
SHARP = [0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0]
VALUES = [(384, "w", 0), (288, "h", 1), (192, "h", 0), (144, "q", 1), (96, "q", 0), (72, "e", 1), (48, "e", 0)]
RESTS = {"w": "\ue4e3", "h": "\ue4e4", "q": "\ue4e5", "e": "\ue4e6"}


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
        beats, _ = map(int, meta["meter"].split("/"))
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
            if at[hand] - start != beats * PPQ:
                raise Bad(f"line {number}: a bar of {(at[hand] - start) / PPQ} beats, not {beats}: {bar.strip()}")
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
            out.append(VALUES[-1])                           # shorter than an eighth: drawn as one
            break
    return out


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


def step_of(pitch, hand):
    return pitch // 12 * 7 + LETTER[pitch % 12] - (37 if hand == RIGHT else 25)


def engrave(song, ppx):
    glyphs = {}

    def glyph(code):
        if code not in glyphs:
            glyphs[code] = gfx.shades(28, 60, code, 14.5, 30.5, centred=True)
        return glyphs[code]
    events, bar = song["events"], song["bar"]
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
    if song["key"]:
        raise Bad("key signatures are not drawn yet")
    for hand, base in ((RIGHT, TREBLE), (LEFT, BASS)):
        chords = {}
        for t, n, p, h in events:
            if h == hand:
                chords.setdefault(t, []).append((n, p))
        free, used = 0, {}                                   # where the last chord ended; sharps already in this bar
        for t in sorted(chords) + [end]:
            while free < t:                                  # rests, bar by bar
                room = min(t, (free // bar + 1) * bar) - free
                if room == bar:
                    s.put(glyph(RESTS["w"]), x_of(free) + (bar * ppx // PPQ - 28) // 2 - 14, base - 30 - 30)
                    free += bar
                    continue
                for ticks, kind, _ in split_value(room):
                    s.put(glyph(RESTS[kind]), x_of(free) - 14, base - (30 if kind == "w" else 20) - 30)
                    free += ticks
                free = max(free, t if t - free < 48 else free)
            if t == end:
                break
            length = min(n for n, _ in chords[t])
            pitches = sorted(p for _, p in chords[t])
            at = t
            while at < t + length:                           # a note over a bar line is drawn again in the next bar, tied
                room = min(t + length, (at // bar + 1) * bar) - at
                for ticks, kind, dot in split_value(room):
                    draw_chord(s, glyph, x_of(at), base, [step_of(p, hand) for p in pitches], pitches, kind, dot,
                               used.setdefault(at // bar, set()))
                    if at > t:
                        tie(s, x_of(at - last), x_of(at), base - step_of(pitches[0], hand) * gfx.UNIT // 2 + 8)
                    last = ticks
                    at += ticks
            free = t + max(n for n, _ in chords[t])
    return s, end


def tie(s, x0, x1, y):
    for x in range(x0 + 5, x1 - 4):
        u = (x - x0 - 5) / max(1, x1 - x0 - 10)
        s.rows[int(y + 4 * 4 * u * (1 - u))][x] = 12


def draw_chord(s, glyph, x, base, steps, pitches, kind, dot, used):
    up = steps[0] + steps[-1] < 8
    for step, pitch in zip(steps, pitches):
        y = base - step * gfx.UNIT // 2
        for k in list(range(-2, step - 1, -2)) + list(range(10, step + 1, 2)):
            s.put(PIC["ledger"], x - 12, base - k * gfx.UNIT // 2 - 12)
        s.put(PIC[{"w": "whole", "h": "half"}.get(kind, "black")], x - 12, y - 12)
        if SHARP[pitch % 12] and pitch not in used:
            s.put(glyph("\ue262"), x - 14 - 14, y - 30)
            used.add(pitch)
        if dot:
            s.put(glyph("\ue1e7"), x + 11 - 14, y - 30 - (5 if step % 2 == 0 else 0))
    if kind == "w":
        return
    far = base - (steps[-1] if up else steps[0]) * gfx.UNIT // 2
    near = base - (steps[0] if up else steps[-1]) * gfx.UNIT // 2
    s.put(PIC[("flag" if kind == "e" else "stem") + ("_up" if up else "_down")], x + 3 if up else x - 7, far - 34 if up else far + 3)
    for y in range(min(far, near), max(far, near)):          # the stem between the notes of a chord
        s.rows[y][x + 5 if up else x - 5] = 15


PIC = dict(gfx.PICTURES)
NAME_COLOUR = {RIGHT: 21, LEFT: 22}      # G_NAME_* in src/f256k_piece.c


def names(song, width, ppx):
    """The letter of every note, straight below it: clear of the staff, or of the note when that is lower."""
    s, chords = Strip(width), {}
    for t, _, p, hand in song["events"]:
        chords.setdefault((t, hand), []).append(p)
    for (t, hand), pitches in chords.items():
        base = TREBLE if hand == RIGHT else BASS
        low = base - step_of(min(pitches), hand) * gfx.UNIT // 2
        y = max(base + (18 if hand == RIGHT else 9), low + 8)
        for p in sorted(pitches, reverse=True):              # a chord's letters one under the other, as its notes are
            signs = [gfx.LETTERS[LETTER[p % 12]]] + ([gfx.LETTERS[7]] if SHARP[p % 12] else [])
            x = LEAD + t * ppx // PPQ - (2 if len(signs) == 1 else 5)
            for sign in signs:
                s.put([[v * NAME_COLOUR[hand] for v in row] for row in sign], x, y)
                x += 6
            y += 8
    return s


def tiles_of(*strips):
    """Both maps, one after the other, over one set of tiles."""
    tiles, number, grid = [bytes(256)], {bytes(256): 0}, []
    for s, row in [(s, row) for s in strips for row in range(ROWS)]:
        for col in range(s.w // TILE):
            t = b"".join(bytes(s.rows[row * TILE + j][col * TILE:(col + 1) * TILE]) for j in range(TILE))
            if t not in number:
                number[t] = len(tiles)
                tiles.append(t)
            grid.append(number[t])
    if len(tiles) > MAX_TILES:
        raise Bad(f"{len(tiles)} different tiles; {MAX_TILES} fit")
    return tiles, grid


def convert(meta, song, ppx=48):
    for field in ("title", "composer", "source", "licence"):
        if not meta.get(field):
            raise Bad(f"no {field}: every piece says what it is, where it is from and under which licence")
    events = sorted(song["events"], key=lambda e: (e[0], e[3], e[2]))
    if not 0 < len(events) <= MAX_EVENTS:
        raise Bad(f"{len(events)} notes; 1 to {MAX_EVENTS} fit")
    if not all(36 <= p <= 96 for _, _, p, _ in events):
        raise Bad("a note is too high or low for a 61-key keyboard (C2 to C7)")
    song = dict(song, events=events)
    strip, end = engrave(song, ppx)
    if strip.w // TILE > MAX_COLUMNS:
        raise Bad("too long")
    if end > 0xffff:
        raise Bad("too long")
    under = names(song, strip.w, ppx)
    tiles, grid = tiles_of(strip, under)

    def name(text):
        return text.encode("ascii", "replace")[:31].ljust(32, b"\0")
    out = b"PCS2" + struct.pack("<HHIHHHHHH", PPQ, ppx, song["tempo"], end, song["bar"], len(events), strip.w // TILE, len(tiles), LEAD)
    out += name(meta["title"]) + name(meta["composer"])
    out += b"".join(struct.pack("<HHBB", *e) for e in events)
    out += struct.pack(f"<{len(grid)}H", *grid) + b"".join(tiles)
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
