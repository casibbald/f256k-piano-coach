# Objectives

## What we are building

A program for the Foenix F256K2 that teaches a person to read music and play real pieces
on a MIDI keyboard. Two activities share one engine:

1. **Note Trainer** - a typing tutor for notes. A note appears on the staff; the player
   names it or plays it. Speed and range grow with the player.
2. **Pieces** - the notation of a piece scrolls right to left past a fixed playhead,
   under an on-screen keyboard. The coach plays the sound, follows the player note by
   note, and offers the four practice aids that make this kind of product work: wait for
   the right notes, slow down, loop a section, one hand at a time.

The Note Trainer comes first. It is the smallest thing that exercises the whole chain
(input, judging, display, sound, scoring), and it is the skill a beginner needs before
the scrolling notation means anything.

## Why

1. **Give the K2 a real application.** Most F256 software is games and demos. The K2's
   MIDI ports, wavetable synth, MP3 codec and case LCD have very little software that
   uses them together. A piano coach needs all of them.
2. **Build on what the Xenon 2 port proved.** The oscar64 + f256lib-oscar64 toolchain,
   a portable core tested on the host, assets prepared by host tools, files loaded from
   the SD card, and CI that builds and packages - all carry over unchanged.
3. **Be useful.** The measure is whether someone learns to read notes and play a piece
   with it.

## Goals for v1

| # | Goal |
| --- | --- |
| G1 | Read a MIDI keyboard on the K2's MIDI IN and know, at any moment, which keys are down |
| G2 | Play piano sound from the SAM2695 for the player's notes and for the coach's part |
| G3 | Note Trainer: graded note-recognition drills on the grand staff, answered by letter name on the K2's keyboard or by key on the MIDI keyboard, scored for accuracy and speed |
| G4 | Pieces: a grand staff with fingering that scrolls right to left past a fixed playhead, under an on-screen keyboard that lights the keys to press and the keys pressed |
| G5 | Practice modes: Listen, Wait, Tempo (50-100 %), Loop over a bar range, right / left / both hands, metronome with count-in |
| G6 | Judge what was played, show it immediately, score the pass, and keep progress on the SD card |
| G7 | Convert ordinary Standard MIDI Files into the program's song format with one host command |
| G8 | Ship a starter library of public-domain pieces graded from first lesson upward |
| G9 | Use the whole board: MIDI out, VS1053b, LCD, RGB LEDs, mouse, flash cartridge, network (see "Using the whole board" in the product design) |

## Non-goals

* F256 Jr., Jr.2 or original F256K support.
* Listening to an acoustic piano through a microphone. The K2 exposes no audio input,
  and pitch detection is not work for this CPU.
* Video of a pianist's hands. The on-screen keyboard takes its place.
* A commercial or pop song catalogue. Arrangements of in-copyright music need licences.
* Accounts, subscriptions, cloud sync.
* Judging expression (dynamics, pedalling, articulation) in v1.

## Success criteria

| # | Criterion | How it is measured |
| --- | --- | --- |
| S1 | Key press to sound: 5 ms typical, 10 ms worst case | Longest gap between two polls of the MIDI FIFO, logged by the program |
| S2 | No MIDI byte lost or misread in a 10-minute session, including running status, active sensing and pedal | Host test on recorded streams; soak test on hardware |
| S3 | Wait mode never advances on a wrong note and never misses a right one | Host regression set of scripted performances |
| S4 | The notation scrolls at 60 Hz; the playhead is never more than one frame off the song clock | Frame counter against timer 0 |
| S5 | Any type 0 or type 1 piano MIDI file converts without hand editing; a piece loads from SD in 3 s or less | Converter run over the whole library in CI; timed on hardware |
| S6 | Build, test and package are each one `make` target, and CI is green on every push to `main` | GitHub Actions |
| S7 | From power-on to the first note of a lesson without typing a command | Flash-cartridge start (M5) |
| S8 | The Note Trainer is fully usable with no MIDI keyboard attached (letter-name answers) | Runs in the emulator |

## Principles

* **Hardware does the hard parts.** Hardware scrolling for the notation, sprites for the
  trainer's notes, CLUT writes to light keys, the synth chip for sound.
* **The host does the slow parts.** Parsing MIDI files, splitting hands, engraving the
  notation: all in the converter, never on the 6502.
* **The core is portable C99.** MIDI parsing, the song clock and the judging rules build
  and run on the host, with tests. Only a thin layer touches registers.
* **Nothing manual.** Every step is a script or a `make` target.
* **Original work only.** See the README.

## Milestones

| # | Name | Delivers | Needs |
| --- | --- | --- | --- |
| M0 | Bring-up probe | `probe.pgz`: shows incoming MIDI bytes, echoes them to the SAM2695, reports FPGA core and version, exercises timer 0, LCD and LEDs. Settles Q3-Q6. | Powered K2, MIDI keyboard |
| M1 | Engine on the host | MIDI parser, clock, judge and the trainer's drill generator, all under host tests | A laptop |
| M2 | Note Trainer | First playable: staff, note sprites moving right to left, letter-name and MIDI answers, sound, levels, scores saved | M1 for the emulator build; M0 for MIDI and sound |
| M3 | First piece | Song format, converter with engraving, scrolling staff, on-screen keyboard, Wait mode | M2 |
| M4 | Practice modes | Tempo, Loop, hands, metronome, scoring, piece menu | M3 |
| M5 | Whole board | LCD, LEDs, MP3 narration and backing on the VS1053b, mouse, MIDI out accompaniment, start from flash cartridge | M4 |
| M6 | Library and course | 30+ graded pieces, a first-lessons course that interleaves trainer drills and pieces, song fetch over the network (stretch) | M4 |
| Later | Roll view | Falling notes over the keyboard as an alternative to notation | M4 |

M1 and the letter-name half of M2 can start now; they need neither the machine nor a
MIDI keyboard.

## Version 2: Studio (not in v1)

Compose, record and layer. A child or student records a part, picks another instrument,
records over it, and plays the result back.

| Idea | Notes |
| --- | --- |
| Record what is played | Key presses are already timestamped by the song clock; v2 writes them out as a Standard MIDI File on the SD card |
| Overdub | Each take goes on its own track and MIDI channel with its own instrument; earlier takes play while the next is recorded |
| Play back on the keyboard's own speakers | K2 MIDI OUT to the keyboard's MIDI IN. Needs a keyboard with a 5-pin MIDI IN that accepts several channels; many Yamaha portables do, some digital pianos have few voices, USB-only models need a host adapter |
| Track screen | Mute, solo, instrument and volume per track; metronome and count-in from v1 |

What v1 must not close off:

* Every input event carries its clock tick and channel, not just "key down".
* Channel and instrument assignment stay in one table (`synth`), not scattered constants.
* "Echo my playing" has three settings, not two: on, off, and *local off* (the K2 echoes
  and the keyboard's own sound is switched off at the keyboard), because a keyboard
  cabled both ways needs one of the last two.
* Recordings use Standard MIDI Files, so the v1 converter can turn a recording into a
  piece to practise.

## Open questions

| # | Question | Blocks |
| --- | --- | --- |
| Q1 | Is the K2 powered yet? Hardware testing needs a power supply. | M0 |
| Q2 | *Answered:* Yamaha Piaggero NP-15, 61 keys, USB TO HOST only. Needs a USB MIDI host box between it and the K2 (see "The keyboard" in the hardware document). Still open: which box, and whether it accepts the NP-15. | M0 |
| Q3 | *Decided (22 Dec 2026):* the graphics are 320x240 with shaded edges. No core or tool we could find offers 640x480 bitmaps, tiles or sprites: the manual, the Foenijs emulator and the MAME driver for the K2's Core2x all draw them at 320x240. Reopen if Foenix names a register for it. | - |
| Q4 | Which of the two DIN sockets is IN and which is OUT? | M0 |
| Q5 | Do the emulators (Foenijs, junior-emulator) model the MIDI UART and SAM2695? If not, sound and MIDI input are hardware-only tests. | Test plan |
| Q6 | CPU clock and timer 0 rate on the K2 as shipped. | Clock maths |
| Q7 | Who is the first learner: a child beginner, an adult beginner, a returning player? | Course content, UI tone |
| Q8 | Licence and visibility of this repository. Nothing here is third-party copyrighted, so it can be public. MIT would match f256lib. | Release |
