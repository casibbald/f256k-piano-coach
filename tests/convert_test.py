#!/usr/bin/env python3
"""tools/convert.py: a piece survives the way through a MIDI file, and bad input is refused."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import convert as c  # noqa: E402

meta, song = c.load(os.path.join(HERE, "..", "songs", "ode-to-joy.notes"))
back = c.read_midi(c.write_midi(song))
assert sorted(back["events"]) == sorted(song["events"])
assert all(back[k] == song[k] for k in ("tempo", "bar", "meter", "key"))
assert c.convert(meta, back)[0] == c.convert(meta, song)[0]

data, strip, facts = c.convert(meta, song)
ppq, ppx, tempo, end, bar, events, columns, tiles, lead = struct.unpack("<HHIHHHHHH", data[4:24])
assert (data[:4], ppq, tempo, end, bar) == (b"PCS2", 96, 600000, 16 * 384, 384)
assert len(data) == 88 + 6 * events + 2 * 2 * 15 * columns + 256 * tiles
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
print("convert: ok")
