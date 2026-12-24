# Technical specification

Draft for M0-M3. Sections marked *spike* are settled by a short experiment, not by
argument.

## 1. Target

* **Machine:** F256K2 only, running the F256K MMU core with the MicroKernel in flash.
  That is what oscar64's `f256k` target and f256lib-oscar64 support today. The W65C816
  runs the 6502 code oscar64 emits.
* **Program format:** PGZ, started from the SD card (`/- coach.pgz`), later from the
  flash cartridge.
* **Display:** 320x240 at 60 Hz for graphics, with the text layer on top at 80x60 for
  sharp lettering. 640x480 graphics when confirmed (Q3).

## 2. Toolchain

The Xenon 2 port's, unchanged:

| Piece | Choice |
| --- | --- |
| Compiler | oscar64, `f256k-support` branch of `sdwfrost/oscar64` (`-tm=f256k`, PGZ output), built from a pinned submodule |
| Hardware library | `sdwfrost/f256lib-oscar64` (MIT). Used: tiles, sprites, bitmap, text, files, keyboard events, timer 0, `f_midi` (note on/off, program change, panic), `f_vs1053b`, `f_lcd`, `f_leds`, `f_mouse`, `f_psg` |
| PGZ fix-up | `tools/pgz_split.py`, carried over from Xenon 2 |
| Upload | `FoenixRetro/FoenixMgr` over the USB debug port (`make upload PORT=...`) |
| Emulators | Foenijs (web) and `FoenixRetro/junior-emulator` for display, keyboard and file work. MIDI and SAM2695 support unknown (Q5) |
| Host tools | Python in the repository's own `.venv` (`make venv`) |

`f_midiin` from f256lib is **not** used. It handles note on and note off only, discards
velocity, treats running status after a note-off as a note-on, and recolours the palette
as a side effect. The parser in section 5 replaces it. `f_midiplay` is not used either:
the coach needs a clock it can stop, slow and rewind.

## 3. Architecture

```
            +------------------- portable core (C99, host-tested) ------------------+
 MIDI IN -->| midi_parse --> keys (128-bit held map + event queue) --> judge         |
            |                                                     ^       |          |
 timer 0 -->| clock (song ticks, tempo map, scale, loop) ---------+       v          |
            | song (events, steps, bars)   drill (trainer generator)    coach        |
            +----------------------------------------------------------- | ----------+
                                                                         v
            +------------------- platform layer (F256K2 only) ----------------------+
            | synth (SAM2695 / VS1053b / PSG)   view_staff   view_trainer   keys_ui |
            | store (SD files, progress)   ui (menus)   lcd   leds                  |
            +-----------------------------------------------------------------------+
```

* `coach` is the state machine for a session (Listen / Wait / Tempo, loop, count-in). It
  consumes judge results and clock ticks and emits *intents*: sound this, light that key,
  scroll to here. It contains no register access.
* The platform layer turns intents into register writes. `src/platform.h` is the only
  header both sides include.
* Every core module compiles with the host compiler under
  `-std=c99 -Wall -Wextra -pedantic -Werror`.

## 4. Main loop and timing

```
forever:
    drain the MIDI receive FIFO into midi_parse          (every pass)
    if timer 0 has fired: advance the clock              (1 kHz)
    run coach; send any sound                            (every pass)
    if start-of-frame: apply scroll, CLUT and sprite updates   (60 Hz)
    do one bounded slice of background work              (file reads, map fill)
```

* **Latency budget (S1).** The FIFO is polled every pass and no pass may run longer
  than 2 ms. Work that cannot fit - loading, filling tile maps - is cut into slices.
  The program records its longest pass and shows it on a debug overlay.
* **Clock.** Timer 0 gives a 1 kHz tick. The clock adds
  `elapsed_us * ppq * scale / (tempo_us * 100)` song ticks in 32-bit fixed point,
  carrying the remainder. Wait mode stops the clock at a step boundary; Loop sets it;
  nothing else in the program keeps time.
* **Display.** All screen writes happen once per frame, after start-of-frame, so the
  scroll and the key lights change together.

## 5. MIDI input

A byte-at-a-time parser (`midi_parse`), with these rules:

* Status bytes `$80`-`$EF` set the running status; data bytes complete a message of the
  right length for that status.
* Real-time bytes `$F8`-`$FF` (clock, active sensing) can arrive anywhere, even inside
  another message, and are dropped without disturbing it.
* System exclusive is skipped up to `$F7`. Other system common bytes clear running status.
* Note-on with velocity 0 is a note-off.
* All channels are accepted and merged.
* Output: `key_down(note, velocity)`, `key_up(note)`, `pedal(on)`; a 128-bit map of
  held keys; a small queue of events for the judge.

Echo: when "echo my playing" is on, note and pedal messages are rewritten to channel 1
and written to the SAM2695. Program changes from the keyboard are not echoed.

## 6. Sound

| MIDI channel | Use |
| --- | --- |
| 1 | The player's own notes (echo) |
| 2, 3 | The coach: right hand, left hand |
| 10 | Metronome (General MIDI percussion) |

* Default voice: General MIDI program 1, Acoustic Grand. Selectable in settings.
* Interface sounds (menu move, wrong-note thud) go to a PSG, so they never interleave
  with a MIDI message in the transmit FIFO.
* VS1053b (M5): MP3 narration and backing tracks streamed from SD in the background slice.
* On pause, exit and loop wrap: all-notes-off on every channel in use.

## 7. Display

Layers, front to back:

| Layer | Content |
| --- | --- |
| Text, 80x60 | Title bar, status bar, menus, help |
| Sprites | Trainer notes, tick and cross markers, finger numbers on keys, playhead cap |
| Tile map 0 | Pieces: the scrolling notation strip. Trainer: the fixed staff |
| Tile map 1 | Pieces: the letters under the notes, scrolled with tile map 0 and shown or hidden by one bit |
| Bitmap 0 | On-screen keyboard and screen furniture |

**On-screen keyboard.** 61 keys, C2 to C7, as on the NP-15: 36 white keys at 8 pixels is
288, which leaves room for a 5x7 letter on each. (All 88 fit at 6 pixels, without letters.)
It is drawn once into the bitmap with a separate colour index for every key. Lighting a
key is one CLUT write, with no redraw.

**Notation strip (Pieces).** The converter engraves the whole piece as one long
picture - grand staff, clefs, key and time signature, notes, rests, beams, accidentals,
bar lines, fingering - with horizontal position proportional to time. It cuts the
picture into 8x8 tiles, drops duplicates, and writes a tile set and a map. On the K2
this is a tile map scrolled horizontally in hardware; the same technique as the Xenon 2
level maps, turned on its side.

* Scroll position is `song_tick * pixels_per_quarter / ppq` minus the playhead's x.
  Seeking, looping and Wait mode are just different values of it.
* Pages: a tile map wider than 255 is not shown (seen in Foenijs), so a longer strip is
  cut into pages of 248 columns, each starting 224 after the one before. The program
  moves the map's address when the playhead passes from one to the next.
* Size: at 32 pixels per quarter note and a 16-tile-high strip, 100 bars of 4/4 is
  1600 x 16 map entries, about 51 KB, held in far memory.
* The strip repeats clef and key signature in a fixed column at the left edge, drawn in
  the bitmap, so they stay visible while the music scrolls under them.
* Tile-map size limits and the number of distinct tiles a real piece produces: *spike*.
  Fallback for a long piece: a ring of columns refilled as it scrolls.

**Trainer.** The staff is a fixed tile map. Each note is a sprite (notehead, with
ledger-line and accidental variants as frames) moving left a few pixels per frame.
Up to eight on screen.

**Resolution.** At 320x240 a staff with 6-pixel line spacing is 24 pixels tall and a
notehead about 7 x 5: plain but readable. If the K2's 640x480 graphics are reachable
(Q3), the converter emits a double-resolution strip and nothing else changes.

## 8. Song file

One file per piece, written by the converter, little-endian, read in sections. The layout
as built is described at the top of `tools/convert.py`; it holds the header, title and
composer, events, tile map and tiles. Bars and steps are worked out by the program. The
full content planned is:

| Section | Holds |
| --- | --- |
| Header | Magic and version; ticks per quarter (96); counts; lowest and highest note; initial tempo; time and key signature; offsets of the sections |
| Info | Title, composer, source, licence, grade |
| Tempo map | (tick, microseconds per quarter) pairs |
| Bars | Per bar: start tick, first event, first step. Used for seeking and loops |
| Events | Per note: start tick as a delta, length, pitch, velocity, hand, finger |
| Steps | Per step and hand set: tick and the pitches that must be down. Precomputed so Wait mode does no searching |
| Tiles | The notation tile set and map, compressed |
| Lesson text | Optional lines shown on the piece page |

Trainer levels and the course are small text tables on the SD card, not code.

## 9. Memory

As in the Xenon 2 port: the program has `$0280`-`$9FFF` (five 8 KB slots, about 40 KB);
`$A000`-`$BFFF` holds the loaded piece's tables (it was planned as a window on far memory);
`$C000`-`$DFFF` is I/O; the kernel sits above.

* The pictures of the notes and clefs (`src/gen_gfx.bin`, 10 KB) are a second segment of
  the `.pgz`, loaded at `$070000`: only the drawing routines (`src/f256k_draw.c`, through MMU slot 5) and the sprites
  read them. Vicky's DMA is not used: many small copies can stop a real K2 for good.
* The loaded piece (events, steps, bars) and the tile data live in far memory. The core
  reads them through an accessor that the platform layer implements with the window,
  and the host tests implement with a plain array.
* Menus, the result screen and the trainer are separate code blocks paged into the
  window, the way the Xenon 2 front end is, so the practice loop stays small.

## 10. Files on the SD card

```
/coach/coach.pgz          program
/coach/*.bin              paged code blocks, fonts, keyboard and staff graphics
/coach/pieces/*.pcs       pieces
/coach/course.txt         lesson order
/coach/trainer.txt        trainer levels
/coach/progress.dat       scores, stars, per-note trainer table, settings
/coach/audio/*.mp3        narration and backing (M5)
```

`tools/make_sd.py` builds this tree under `build/sd/`.

## 11. Host tools

| Tool | Does |
| --- | --- |
| `tools/convert.py` | MIDI or MusicXML in, `.pcs` out: reads tracks and tempo, splits hands, quantises onsets into steps, engraves and tiles the notation, checks the licence record |
| `tools/make_sd.py` | Assembles the SD tree |
| `tools/pgz_split.py` | PGZ fix-up, from Xenon 2 |
| `tools/midi_record.py` | Captures a MIDI keyboard on the host into a byte-stream file for the tests |

Engraving is the largest unknown in the converter. First choice: render with an
existing open-source engraver at a fixed pixel scale and re-space to time-proportional
positions; otherwise draw from a small glyph set of our own. *Spike* in M3.

## 12. Build, test, CI

| Target | Does |
| --- | --- |
| `make deps` / `toolchain` / `venv` | Submodules, oscar64, Python environment |
| `make check` | Host-compiler syntax and warning pass over the core |
| `make test` | Host tests: MIDI parser on recorded and hand-built streams; judge on scripted performances; clock against known tempo maps; drill generator; converter golden files |
| `make songs` | Converts everything in `songs/`, failing on a missing licence record |
| `make f256k` | Builds the program and `build/sd/` |
| `make probe` | Builds the M0 hardware probe |
| `make package` | Zips `build/sd/` with a version from the tag or commit |
| `make upload PORT=...` | Sends the program over the USB debug port |

CI on every push to `main`: build oscar64 from the pinned submodule, then
`make check test songs f256k package`. A `v*` tag publishes the package as a release.
Unlike Xenon 2 there is no private companion repository: everything the build needs is
openly licensed and lives here.

## 13. Risks

| Risk | Effect | Answer |
| --- | --- | --- |
| No way to test MIDI or sound without the powered machine (Q1, Q5) | Input and audio bugs found late | Portable core under host tests; letter-name trainer runs in the emulator; M0 probe as soon as the unit is powered |
| Engraving quality at 320x240 | Notation hard to read | Larger staff spacing, one hand per staff, zoom; 640x480 if available |
| Tile count or map size exceeds what VICKY allows | Long pieces do not fit | Ring-buffer columns; split long pieces into sections |
| A pass of the main loop exceeds 2 ms | Audible lag on echo | Slice the work; measure with the built-in pass timer; if needed, poll the FIFO from the timer interrupt |
| Echo loop through MIDI OUT | Doubled or stuck notes | "Echo my playing" switch; wiring note on the settings page; panic on exit |
| Timer 0 rate differs on the K2 (Q6) | Tempo wrong | Probe measures it against the frame counter |
