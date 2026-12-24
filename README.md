# F256K Piano Coach

A piano-learning program for the Foenix F256K2. It starts as a typing tutor for music:
a note appears on the staff and you name it or play it. Then it teaches pieces: plug a
MIDI keyboard into the back of the machine, pick a piece, and the notation scrolls past
a playhead while the coach listens to what you play and waits, slows down or loops
until you have it.

![A drill: notes travel right to left, the hint flashes the letter D](docs/images/screen-drill.png)

![A piece: Ode to Joy waits at the lit band for the E that is lit on the keyboard, with letters on the keys and under the notes; bars 1 and 2 are being repeated](docs/images/screen-piece.png)

![The pieces, by level, with the stars earned](docs/images/screen-pieces.png)

![Minuet in G in Tempo mode: key signature, beams, both hands](docs/images/screen-minuet.png)

![Results: three stars for playing it in time at full speed](docs/images/screen-results.png)

| Choosing a level | A missed note shows its name |
| --- | --- |
| ![The menu: six levels, pace, hints, MIDI options](docs/images/screen-menu.png) | ![A missed low C in orange with its name under it](docs/images/screen-missed.png) |

*Screenshots from the Foenijs emulator, F256K2 model.*

**Status:** the Note Trainer runs in the Foenijs emulator (F256K2 model): six levels, two
paces, hints, answers by letter or MIDI key. So do eight pieces, from "Au clair de la
lune" to "Fur Elise": the notation scrolls and waits for the right notes, right, left or both hands, or plays
itself. K puts letters on the keys, N puts them under the notes.
LEFT and RIGHT go a bar at a time, L repeats a range of bars, M is the metronome with a
bar counted in. In Tempo mode the music does not wait: every note is on time, early, late
or missed, and the results give stars and name the bars to practise. Not yet run on the real machine.

## Building

```sh
make deps toolchain   # once: oscar64, f256lib-oscar64, FoenixMgr
make check test       # the portable core, on the host
make f256k            # build/sd/coach: copy the folder to the SD card, start with "/- coach/coach.pgz"
```

## Documents

| Document | What it settles |
| --- | --- |
| [docs/OBJECTIVES.md](docs/OBJECTIVES.md) | Why this exists, goals, non-goals, success criteria, milestones, open questions |
| [docs/PRODUCT_DESIGN.md](docs/PRODUCT_DESIGN.md) | Who it is for, screens, practice modes, how playing is judged, content |
| [docs/HARDWARE.md](docs/HARDWARE.md) | The F256K2 as we have it: specification, rear panel, registers, what each part is used for |
| [docs/TECHNICAL_SPEC.md](docs/TECHNICAL_SPEC.md) | Architecture, timing, MIDI, song format, rendering, toolchain, tests, CI |

## Scope

* **F256K2 only.** The program depends on hardware the F256 Jr. and the original F256K
  do not have (MIDI in, the SAM2695 wavetable synth, the VS1053b codec, the case LCD).
  There is no fallback path for those machines.
* **MIDI in, not a microphone.** The coach reads note events from a keyboard. It does
  not listen to an acoustic piano.

## Adding a piece

A piece is a `.notes` text file (see `songs/ode.notes`) or a MIDI file with a
`.json` beside it for title, composer, source and licence, which are required.

```sh
.venv/bin/python tools/convert.py songs/NAME.mid build/sd/coach/NAME.pcs --png build/strip.png
```

The converter draws the notation; `--png` shows it. `make f256k` converts everything in
`songs/`, and the program lists every `.pcs` file on the card (up to 16; names of up to 15
characters). It draws key signatures up to four sharps or flats, accidentals, beams, and
notes from whole to sixteenth. Not drawn yet: triplets, and two voices in one hand.

## Trying it

Each release has a `piano-coach-<version>.zip` with the program and a README: the steps for
the Foenijs web emulator (nothing to install) and for a real F256K2.

Every push to `main` is built and tested by `.github/workflows/ci.yml`. A tag publishes a
release: `git tag v0.1.0 && git push origin v0.1.0`.

## Third-party material

The notes and clefs in `src/gen_gfx.bin` are rendered from the Bravura music font,
(c) Steinberg Media Technologies GmbH, SIL Open Font License 1.1 (`tools/fonts/`).

## Where the design comes from

The feature set is the one every piano-learning product in this category advertises:
wait for the right notes, slow the piece down, loop a section, practise one hand. The
reference was Flowkey's public product page. This is an original implementation:

* no code, data, arrangements, video or artwork from Flowkey or any other commercial
  product is used, examined or stored here;
* the music is public-domain or openly licensed, and every piece records its source and
  licence (see "Content" in the product design).

## Planned layout

```
src/          portable core (C99, builds on the host) + F256K2 platform layer
tools/        host tools (Python): song converter, SD packaging
songs/        source pieces (MIDI / MusicXML) with licence records
tests/        host tests and the hardware probe program
third_party/  oscar64, f256lib-oscar64, FoenixMgr as pinned git submodules
docs/         these documents
```
