# Product design

## Who it is for

A beginner who has a keyboard and wants to read music and play pieces. The working
assumption is that this includes children, so the first screens need no reading of
instructions and no typed commands. (Open question Q7 in the objectives.)

## What the player needs

* The F256K2, a display on its HDMI socket, speakers or headphones.
* A MIDI keyboard with a 5-pin DIN MIDI OUT, cabled to the K2's MIDI IN. A USB-only
  keyboard needs a USB-MIDI host adapter in between; the K2 has no USB host port.
* Nothing else for the Note Trainer's letter-name drills: those use the K2's own keys.

## Flow

```
Power on
  Home
    Note Trainer --> level --> drill --> result
    Pieces ------> piece page (hands, mode, tempo, loop) --> practice --> result
    Course ------> next lesson (a trainer drill or a piece, chosen for you)
    Free play ---> the K2 as a sound module: pick a voice and play
    Settings
```

"Course" is the default for a new player: it always has one obvious next thing to do.

## Activity 1: Note Trainer

A typing tutor, with notes instead of letters.

**What happens.** A grand staff stays still. Notes enter at the right edge and travel
left toward a marked line. The player answers each note before it reaches the line. A
right answer plays the note and clears it; a wrong one flashes the note red and sounds
a soft thud; a note that reaches the line counts as missed and shows its name.

Notes are drawn as whole, half, quarter and eighth notes, never the same twice running.
Only the pitch is asked for; the shapes are there so that they become familiar.

**Two ways to answer.**

| Answer mode | Input | Teaches | Needs |
| --- | --- | --- | --- |
| Name it | Letter keys A-G on the K2 keyboard (with `+` / `-` for sharp / flat at later levels) | Reading: which note is this | Nothing extra; runs in the emulator |
| Play it | The matching key on the MIDI keyboard | Reading plus where it lives on the keys | MIDI keyboard |

**Two paces.**

* *Calm*: one note sits at the line until answered. No clock. For first contact.
* *Flow*: notes keep coming; the speed rises while the player keeps up and falls after
  misses, like a typing tutor's adaptive speed.

**Levels.**

| Level | Notes | New idea |
| --- | --- | --- |
| 1 | C4-G4, treble | Middle C position, right hand |
| 2 | C3-G3, bass | Left hand |
| 3 | Treble staff lines and spaces | E G B D F / F A C E |
| 4 | Bass staff lines and spaces | G B D F A / A C E G |
| 5 | Both staves mixed | Switching clefs |
| 6 | Ledger lines between and outside the staves | |
| 7 | Sharps and flats as accidentals | Black keys |
| 8 | Key signatures | The signature changes the answer |
| 9 | Two notes at once | Intervals, then triads (Play it only) |

**Scoring.** Accuracy, notes per minute, and median response time. The trainer keeps a
table of how often and how fast each note has been answered; weak notes are drawn more
often. A level is passed at 90 % accuracy over 40 notes at that level's target pace.

**Hints.** Switchable with H, on to begin with. The letter of the note waiting for an
answer flashes in the row C D E F G A B under the staff. A drill played with hints does
not pass the level or set a best result, so the last step is always without them.

**In Pieces** three aids switch separately: H names the notes to play now, K puts the
letters on the on-screen keys, N puts each note's letter under it, moving with it. The
on-screen keyboard has 61 keys, C2 to C7, like the keyboard the project is built for.

**Further aids, on at early levels and switchable.** The answered note's name under the note;
note names on the on-screen keys; landmark notes (middle C, treble G, bass F) in a
second colour.

## Activity 2: Pieces

### The practice screen

```
+--------------------------------------------------+
| Minuet in G - Petzold        bar 5/32   q=80  75% |  title, position, tempo
+--------------------------------------------------+
| |  | | |  | | | |  | | |  | | | |  | | |  | | |  |
| |  |#| |  |#|#| |  |#| |  |#|#| |  |#| |  |#|#|  |  on-screen keyboard:
| |__|_|_|__|_|_|_|__|_|_|__|_|_|_|__|_|_|__|_|_|__|  keys to press and keys
|  .   .   3   .   .   .   1   .   .   .   .   .    |  pressed light up; finger
+--------------------------------------------------+  number on the next key
|            :                                      |
|   treble  -:--o-----o--------o-----|--o----o---   |  grand staff with
|           -:-----o-------o---------|-----o-----   |  fingering, scrolling
|            :                                      |  right to left
|   bass    -:--o--------------o-----|--o--------   |
|           -:-----------------------|-----------   |
|            ^ playhead (fixed)                     |
+--------------------------------------------------+
| WAIT   hands: R   loop: 5-8   92%      F1 help    |  mode, hands, loop, score
+--------------------------------------------------+
```

* The **keyboard** is on top, the **notation** below it. The notation moves right to
  left; the playhead does not move. What is at the playhead is what to play now.
* Notation is spaced in proportion to time, so the scroll position is the song
  position. A bar is always the same width within a piece.
* Fingering (1-5) is printed above right-hand notes and below left-hand notes when the
  source has it, and repeated on the lit key.
* In Wait mode the notation stops with the next note on the playhead until it is played.

### Practice modes

| Mode | What the coach does | Use |
| --- | --- | --- |
| Listen | Plays the piece; notation and keys follow | Hear it first |
| Wait | Stops at every note or chord until the right keys are down | Learning the notes |
| Tempo | Keeps time at 50-100 % of the marked tempo and does not stop | Learning the rhythm |

Options on top of any mode:

| Option | Behaviour |
| --- | --- |
| Hands | Right, left or both. The coach plays the hand you are not practising, or stays silent. |
| Loop | Mark a start bar and an end bar; the range repeats, and each round is scored by itself. Without the metronome it repeats without a gap. |
| Tempo | 50-100 % in steps of 5. Scroll speed follows. |
| Metronome | Click on the beat, accent on the bar; one bar counted in before every start and every round. In Wait it clicks when the music reaches a beat; playing ends the count-in. |

### How playing is judged

A **step** is every note of the practised hand or hands that starts at the same moment.

* **Wait mode.** A step is done when each of its pitches has been pressed since the step
  became current, in any order; they need not be held together. A key that is not in the step lights red and counts as
  a wrong note; it does not block. Releases are not judged.
* **Tempo mode.** A note within 60 ms of its time is *on time*; within 150 ms *early*
  or *late*; outside that, or never played, *missed*. Windows are fixed in real time,
  so slowing the piece makes them easier to hit. (Starting values; tune on hardware.)
  Tempo always counts a bar in, also after a pause, which starts the bar again.
* **Small keyboards.** Setting "any octave": a note is right if its name is right,
  whatever the octave. On by default when the piece's range is wider than the keyboard
  reported in settings.
* Not judged in v1: note length, loudness, pedal.

### Feedback

| Where | Shows |
| --- | --- |
| On-screen key | Blue / orange = press now (right / left hand); green = pressed correctly; red = wrong |
| Notation | Tempo: a tick, an arrow (early or late) or a cross above each passed note, travelling off with it |
| Sound | The player's own note; a soft thud for a wrong one (switchable) |
| Status bar | Running accuracy for this pass |
| Keyboard LEDs | Beat flash; green on a completed loop |
| Case LCD | Piece title and tempo; pass result |

### Result and progress

After a pass: accuracy, timing breakdown (Tempo mode), the bars with most errors, and
one suggestion ("loop bars 9 and 10 at 80 %"), which L takes up. Stars: Wait can earn one
(90 % right); Tempo one at 70 %, two at 85 %, three at 95 % at full speed, a badly timed
note counting half. Only a pass played straight through is kept as a best result, one for
each choice of hands. Progress per piece and
per trainer level is saved to the SD card; Home shows "Continue".

### Controls

| Key | Action |
| --- | --- |
| SPACE | Pause / resume |
| LEFT / RIGHT | Back / forward one bar (LEFT, well into a bar: to its start) |
| UP / DOWN | Tempo +10 % / -10 % |
| RETURN | Restart from the loop start or the beginning |
| W | Mode: Wait / Tempo / Listen |
| R | Hands: right / left / both |
| L | Loop: mark start, mark end, clear |
| M | Metronome on / off |
| H, K, N | Hint, key names, note names on / off |
| Q or RUN STOP | Back; from the first screen, out of the program (the K2 restarts) |

The mouse (PS/2) can drag a loop range on the bar ruler once M5 lands. Every action
stays reachable from the keys.

## Content

**Formats.** A piece starts as a Standard MIDI File (type 0 or 1) or MusicXML. The host
converter turns it into one file for the SD card (see the technical spec). Right and
left hand come from separate tracks or channels where the source has them, otherwise
from a split point.

**Sources.** Only music that is in the public domain or openly licensed, taken from
sources that say so (for example the Mutopia Project), or arranged by us. A composition
being old is not enough: a modern edition or someone's MIDI sequencing of it can carry
its own rights. Each piece in `songs/` has a record of title, composer, source URL,
licence and any changes made, and CI fails a piece without one.

**Starter library (draft).** Graded, short, and worth playing:

| Grade | Examples |
| --- | --- |
| First notes | Five-finger tunes and folk songs in C position; Beyer Op. 101 opening studies |
| Early | Bach / Petzold pieces from the Anna Magdalena notebook; Schumann Op. 68 nos. 1-5 |
| Developing | Burgmuller Op. 100; Clementi Sonatinas Op. 36; Czerny Op. 599 selections |
| Showpieces | Beethoven "Fur Elise"; Bach Prelude in C, BWV 846; Satie Gymnopedie no. 1 |

**Course.** An ordered list of lessons. Each lesson is a trainer drill or a piece with
preset options (for example "bars 1-4, right hand, Wait"), plus a line or two of text
and, from M5, spoken narration.

## Using the whole board

| Part | Use | Milestone |
| --- | --- | --- |
| MIDI IN | The player's keyboard | M0 |
| SAM2695 wavetable synth | Piano sound for player and coach; metronome on the percussion channel | M0 |
| Optical keyboard | All controls; letter-name answers in the trainer | M2 |
| SD card | Program files, pieces, progress | M2 |
| Tile maps, sprites, bitmap, text layer | Scrolling notation, trainer notes and markers, on-screen keyboard, crisp 80-column text | M2-M3 |
| PSG / SID | Interface sounds, kept off the MIDI stream | M2 |
| Keyboard RGB LEDs | Beat and result signals | M5 |
| Case LCD | Title, tempo, result | M5 |
| VS1053b | Spoken lesson narration and backing tracks as MP3 from SD; a second synth voice | M5 |
| MIDI OUT | Sends the coach's part to an external instrument, so a digital piano can play its own accompaniment | M5 |
| PS/2 mouse | Loop selection, menus | M5 |
| Flash cartridge | Program starts at power-on | M5 |
| Ethernet / Wi-Fi | Fetch new pieces into the SD card | M6 (stretch) |
| OPL3 | Alternative voices in Free play | M6 |
| 640x480 graphics | Notation at twice the detail, if the core exposes it (Q3) | When confirmed |

Not used: IEC drive port, joystick and NES/SNES pad ports.

## Out of scope for v1

Composing, recording and overdubbing (planned as "Version 2: Studio" in the objectives);
duets with two keyboards; score import on the machine itself (conversion happens on the
host).
