#!/usr/bin/env python3
"""tools/convert.py: a piece survives the way through a MIDI file, and bad input is refused."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import convert as c  # noqa: E402

meta, song = c.load(os.path.join(HERE, "..", "songs", "ode.notes"))
back = c.read_midi(c.write_midi(song))
assert sorted(back["events"]) == sorted(song["events"])
assert all(back[k] == song[k] for k in ("tempo", "bar", "meter", "key"))
assert c.convert(meta, back)[0] == c.convert(meta, song)[0]

data, strip, facts = c.convert(meta, song)
ppq, ppx, tempo, end, bar, events, columns, tiles, lead, beat, key, level, margin, pages = struct.unpack("<HHIHHHHHHHbBHH", data[4:32])
assert (data[:4], ppq, tempo, end, bar) == (b"PCS4", 96, 600000, 16 * 384, 384)
assert (beat, key, level) == (96, 0, 1)
assert pages == 1 and len(data) == 96 + 174 * margin + 6 * events + 2 * 2 * 15 * columns + 256 * tiles
assert events == len(song["events"]) and facts["bars"] == 16

one = "title: t\ncomposer: c\nsource: s\nlicence: l\ntempo: 60\nmeter: 4/4\n"


def refused(text, why):
    try:
        c.convert(*c.read_notes(text))
    except c.Bad as e:
        assert why in str(e), e
    else:
        raise AssertionError("not refused: " + why)


c.convert(*c.read_notes(one + "R: c4+e4+g4:2 r:1 f#4:1 | f#4:3 a4:.5 c6:.5\nL: r:4 | c2:1 r:3\n"))
refused(one + "R: c4:3", "not 4")
refused(one.replace("licence: l", "x: l") + "R: c4:4", "licence")
refused(one + "R: c4:4 | c4:4\nL: c3:4", "end together")
refused(one + "R: c8:4", "too high")
refused(one + "R: b1:4", "too high or low")

long_note = dict(song, events=[(0, 96, 60, 1), (288, 192, 64, 1)])     # over a bar line: tied, not lost
c.convert(meta, long_note)

assert [c.spell(p, 1) for p in (66, 65)] == [(3, 1), (3, 0)] and c.spell(70, -1) == (6, -1) and c.spell(70, 0) == (5, 1)
assert c.in_key(3, 1) == 1 and c.in_key(0, 1) == 0 and c.in_key(6, -1) == -1 and c.in_key(2, -2) == -1 and c.in_key(2, -1) == 0
assert c.split_rest(72, 72) == [(24, "s"), (48, "e")] and c.split_rest(0, 288) == [(192, "h"), (96, "q")]
c.convert(*c.read_notes(one.replace("4/4", "3/8") + "key: 2\nR: c5:.25 c#5:.25 f5:.5 f#5:.25 r:.25 | e4+g4:.75 a4:.25 b4:.25 c5:.25\n"))
refused(one.replace("4/4", "3/8") + "R: c4:1", "not 1.5")

for name in sorted(os.listdir(os.path.join(HERE, "..", "songs"))):     # every piece converts, and survives MIDI
    if name.endswith(".notes"):
        meta, song = c.load(os.path.join(HERE, "..", "songs", name))
        assert sorted(c.read_midi(c.write_midi(song))["events"]) == sorted(song["events"]), name
        song = dict(song, events=sorted(song["events"]))
        c.engrave(song, 96)
        assert song["drawn"] >= len(song["events"]), name           # (more when some are tied)

long = c.Strip(300 * 16)                                                # two pages: the second starts at column 224
long.rect(230 * 16, 100, 16, 1, 5)
_, grid, width, pages = c.tiles_of(long)
assert (width, pages, len(grid)) == (248, 2, 2 * 15 * 248)
assert [i for i, t in enumerate(grid) if t != grid[0]] == [6 * 248 + 230, (15 + 6) * 248 + 6]
print("convert: ok")
