#!/usr/bin/env python3
"""Split PGZ segments that start below $8000 and run past it, and add files as segments.

The F256's program loader runs with its own code mapped at $8000 and upwards.  A
segment that starts below $8000 is written straight through the CPU's address space,
so whatever part of it lies at $8000 or above lands on the loader's ROM and is lost
(seen in the Foenijs emulator with the stock firmware: the machine resets instead of
starting the program).  A segment that starts at $8000 or above is loaded correctly,
so the fix is to cut such a segment in two at $8000.  oscar64 writes one segment per
region, and the program region can reach past $8000.

(First written for the Xenon 2 port, which found this out.)
"""
import sys

CUT = 0x8000


def split(data):
    if data[:1] != b"Z":
        raise ValueError("not a PGZ file (24-bit variant)")
    out, p, cuts = bytearray(b"Z"), 1, 0
    while p < len(data):
        addr = int.from_bytes(data[p:p + 3], "little")
        size = int.from_bytes(data[p + 3:p + 6], "little")
        body = data[p + 6:p + 6 + size]
        p += 6 + size
        parts = [(addr, body)]
        if size and addr < CUT < addr + size:
            parts = [(addr, body[:CUT - addr]), (CUT, body[CUT - addr:])]
            cuts += 1
        for a, b in parts:
            out += a.to_bytes(3, "little") + len(b).to_bytes(3, "little") + b
    return bytes(out), cuts


def main():
    if len(sys.argv) < 3 or len(sys.argv) % 2 == 0:
        sys.exit("usage: pgz_split.py in.pgz out.pgz [address file]...")
    with open(sys.argv[1], "rb") as fh:
        data, cuts = split(fh.read())
    for at, path in zip(sys.argv[3::2], sys.argv[4::2]):       # first in the file: the last segment starts the program
        with open(path, "rb") as fh:
            body = fh.read()
        data = b"Z" + int(at, 0).to_bytes(3, "little") + len(body).to_bytes(3, "little") + body + data[1:]
    with open(sys.argv[2], "wb") as fh:
        fh.write(data)
    print(f"{sys.argv[2]}: {len(data)} bytes, {cuts} segment(s) cut at ${CUT:04X}")


if __name__ == "__main__":
    main()
