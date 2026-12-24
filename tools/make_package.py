#!/usr/bin/env python3
"""Pack the program for anyone who wants to try it, in an emulator or on the machine.

    build/piano-coach-<version>.zip      (<version>: git describe - a tag, or the commit)
        coach/          the folder for the SD card: coach.pgz, the program, and *.pcs, the pieces
        README.txt      how to start it in either place, the keys, what to report
        LICENSES.txt    the notices of what is built into it

Run by "make package" after the program has been built.
"""
import os
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = "https://github.com/casibbald/f256k-piano-coach"

README = """\
PIANO COACH for the Foenix F256K2 - test build {version}

A typing tutor for music: a note appears on the staff, you name it or play it.
Then pieces, from Au clair de la lune to Fur Elise: the music waits for you to play the
right note, or keeps time and tells you how you did.
So far it has only run in an emulator.  If you have the real machine, you may be the
first to try it, so anything you see is useful - including "it did nothing".


IN AN EMULATOR (nothing to install)

  1. Open https://www.white-flame.com/foenijs/ in Chrome, and choose the model
     "F256K2" under the screen.
  2. It needs a memory card to save the program on.  If none is inserted, open
     "Card Library", make one with "New Card", and press "Insert".
  3. Drag the folder "coach" onto "Drop files/folders here" in the SD Card panel.
     Then drag coach/coach.pgz onto "Drop here to save and run".
  4. Click on the screen, so that it gets your key presses.


ON AN F256K2

  1. Copy the folder "coach" to the SD card.  The card must be FAT32 (not exFAT, which
     is what a card over 32 GB comes with), with an MBR partition table; only its first
     partition is seen.  Cards of 2 GB and less do not work.
  2. At the BASIC prompt type

         /- coach/coach.pgz

     and press Return.

  A MIDI keyboard is optional.  Its MIDI OUT goes to the K2's MIDI IN; one that has
  only USB needs a USB MIDI host box in between.


KEYS

  Menu      1-6 start a level     P pace: Calm waits for you, Flow keeps coming
            H hints on or off     O a played note counts in any octave, or only exactly
            S who makes the sound when you play a MIDI keyboard: the K2 or the keyboard
  Playing   C D E F G A B name the note, or play it      SPACE pause
            H hints on or off     Q back to the menu
  Pieces    M in the menu lists them; press a piece's letter.  Play the lit keys, or press the notes' letters.
            R right, left or both hands     UP/DOWN speed
            SPACE pause     RETURN from the start     Q back to the list
            W goes round the modes: Wait (stops for you), Tempo (does not, and marks your
              timing), Listen
            LEFT/RIGHT a bar back or on     M metronome, with a bar counted in
            L repeat bars: press it at the first, again at the last, once more to stop
            K letters on the keys     N letters under the notes     H what to play next

  With hints on, the letter of the note flashes.  A level is passed with 90% right and
  hints off.  Best results are kept on the card, in coach.dat and a .dat for each piece.
  Keep the folder's name: the program looks for its files in "coach".


WHAT TO REPORT, at {repo}/issues

  * The build: {version}.  The emulator, or the machine and how old it is.
  * Does the menu come up?  Are the notes smooth and in the right place on the lines?
  * Do you hear a piano when an answer is right, and a knock when it is wrong?
  * With a MIDI keyboard: which one, which of the two sockets worked, and is there
    any delay between the key and the sound?
  * A photograph of the screen helps more than a description.
"""


def version():
    return subprocess.run(["git", "describe", "--tags", "--always", "--dirty"], cwd=ROOT,
                          check=True, capture_output=True, text=True).stdout.strip()


def licences():
    parts = [("f256lib-oscar64, the hardware library built into coach.pgz",
              "third_party/f256lib-oscar64/LICENSE"),
             ("Bravura, the font the notes and clefs were drawn from", "tools/fonts/Bravura-LICENSE.txt")]
    out = [f"Piano Coach: source at {REPO}\n\n"
           "Compiled with oscar64 (https://github.com/sdwfrost/oscar64, GNU GPL version 3),\n"
           "whose start-up and arithmetic routines are part of the program.\n"]
    for title, path in parts:
        with open(os.path.join(ROOT, path), encoding="utf-8") as fh:
            out.append("\n" + "=" * 78 + f"\n{title}\n" + "=" * 78 + "\n\n" + fh.read())
    return "".join(out)


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: make_package.py coach.pgz [piece.pcs ...]")
    name = version()
    path = os.path.join(ROOT, "build", f"piano-coach-{name}.zip")
    files = []
    for source in sys.argv[1:]:
        with open(source, "rb") as fh:
            files.append(("coach/" + os.path.basename(source), fh.read()))
    files += [("README.txt", README.format(version=name, repo=REPO).replace("\n", "\r\n").encode()),
             ("LICENSES.txt", licences().replace("\r\n", "\n").replace("\n", "\r\n").encode())]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for member, data in files:
            z.writestr(f"piano-coach-{name}/{member}", data)
    print(f"{os.path.relpath(path, ROOT)}: {os.path.getsize(path)} bytes")


if __name__ == "__main__":
    main()
