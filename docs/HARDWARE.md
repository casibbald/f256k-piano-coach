# Hardware: the F256K2

Sources, in order of trust for this document:

1. **Unit** - the machine itself, from the photographs in `images/` (22 Dec 2026).
2. **Spec** - Foenix's product page, https://c256foenix.com/f256k2/
3. **Wiki** - https://f256wiki.wildbitscomputing.com/ ("Use the Sam2695 Dream MIDI chip", "Use the VS1053b chip")
4. **Lib** - `f256lib-oscar64` (`f256lib/f256_regs.h` and the `f_*.c` modules), as pinned in the Xenon 2 repository

Anything marked *confirm* has not been checked on the unit and is settled by the M0 probe.

## Specification (Spec)

| Area | As listed |
| --- | --- |
| CPU | W65C816 on board. FPGA cores: F256K MMU core (8 KB memory blocks); F256K Extended core (65816, flat 16 MB); 6809 core; 68000 core (upcoming). Clock speed not listed - *confirm* |
| Memory | 1M x 16 SRAM (code and data); 512K x 8 flash; 64M x 16 DDR3 (graphics and data) |
| Video | VICKY "The Fourth", DVI on an HDMI connector |
| Text | 80x60, 40x60, 80x30, 40x30 at 60 Hz; 80x50, 40x50, 80x25, 40x25 at 70 Hz |
| Graphics, F256K-compatible | 320x240 at 60 Hz, 320x200 at 70 Hz; 256 colours, 8 bpp, four CLUTs; three layers, each bitmap or tile map; 64 sprites of 8, 16, 24 or 32 pixels; DMA engine |
| Graphics, K2 only | 640x480 at 60 Hz, 640x400 at 70 Hz, 32-bit colour. More bitmaps, sprites and tiles are listed as planned |
| Sound in the FPGA | 2 x SN76489 PSG; 2 x SID; OPL3 |
| Sound chips | DREAM SAM2695 wavetable synth; VLSI VS1053b (MP3 and other decoding, MIDI synth) |
| Audio out | RCA stereo line out; 3.5 mm headphone jack |
| MIDI | External MIDI connectors (listed as an optional kit; fitted on this unit) |
| Storage | External full-size SD slot; internal microSD (installed); IEC port with fast mode |
| Network | Wiznet W6100L Ethernet; Wiznet Wi-Fi module; both with on-chip IP stacks |
| Input | 2 x DB9 Atari-style joystick; mini-DIN 9 for NES/SNES pads (adapter); PS/2 mouse or keyboard |
| Keyboard | Gateron KS-22 optical switches, 66 keys, four programmable RGB status LEDs |
| Case LCD | 280x240, 16 bpp, over SPI |
| USB | USB-C: FPGA programming, debug port (direct memory read and write), serial. No USB host |
| Expansion | Slot for a 256K RAM cartridge, a 256K flash cartridge or an I/O card |
| Firmware | MicroKernel and SuperBASIC in flash; can be reflashed |

## This unit (Unit)

Top (`images/f256k2-top.jpg`): F256K2 badge; a **256K flash expansion** cartridge in the
slot; the LCD window at top right; function keys F1-F8 in a column at the right;
Wi-Fi antenna fitted.

Rear panel, left to right as seen from behind (`images/f256k2-rear-panel.jpg`):

| # | Connector | Purpose | Used by Piano Coach |
| --- | --- | --- | --- |
| 1 | Small push button | Reset - *confirm* | |
| 2 | Rocker switch | Power | |
| 3 | DC barrel jack | Power in - voltage and polarity *confirm* before connecting a supply | |
| 4 | USB-C | FPGA programming, debug, serial | Development: upload over the debug port |
| 5 | PS/2, green | Mouse (or keyboard) | Mouse, M5 |
| 6 | Mini-DIN | NES/SNES pad adapter | No |
| 7 | Large DIN | IEC serial bus | No |
| 8 | 2-way DIP switch | Boot option - function *confirm* | |
| 9 | HDMI | DVI video | Yes |
| 10 | RJ45 | Ethernet | M6 |
| 11 | 3.5 mm jack | Headphones | Yes |
| 12 | RCA white / red | Stereo line out | Yes |
| 13 | DIN-5 | MIDI - IN or OUT, *confirm* which | Yes |
| 14 | DIN-5 | MIDI - the other one | M5 |
| 15 | SMA | Wi-Fi antenna | M6 |

The two DB9 joystick ports are not on the rear panel and are not in the photographs.

## The keyboard: Yamaha Piaggero NP-15

From Yamaha's owner's manual and retailer listings; the NP-35/NP-15 "MIDI Reference"
on Yamaha's downloads site has the detail and has not been read yet.

| Item | Value |
| --- | --- |
| Keys | 61, touch-sensitive (a standard 61-key range is MIDI notes 36-96 - *confirm*) |
| Voices / polyphony | 15 / 64 |
| MIDI | Over USB TO HOST only, send and receive. No 5-pin DIN sockets |
| Settings | Local Control on/off; MIDI transmit channel; MIDI receive channel; program change and control change on/off |
| Pedal | Sustain jack |
| Audio in | None |

**Connecting it.** The NP-15 is a USB *device*; the K2 has no USB host. A **USB MIDI
host box** sits between them (a plain USB-to-MIDI cable is the wrong part: that is also a
USB device, made for plugging a DIN keyboard into a computer).

```
NP-15 [USB TO HOST] --usb--> [USB host port]  host box  [MIDI OUT] --din--> [MIDI IN]  K2
                                              host box  [MIDI IN]  <--din-- [MIDI OUT] K2
```

One box carries both directions, so the second cable is all that playback through the
NP-15's speakers needs.

What this means for the design:

* **61 keys.** Pieces wider than five octaves need the "any octave" rule or a
  transposed arrangement; the converter reports a piece's range against 36-96.
* **Local Control exists**, so all three echo settings are usable: echo on with the
  NP-15's speakers down; echo off with the NP-15 playing itself; local off with the K2
  deciding what sounds.
* **One receive channel setting, 15 voices.** The NP-15 probably plays one part at a
  time - *confirm* in the MIDI Reference. Layered playback of several instruments
  (version 2) should come from the K2's SAM2695 through the line out, with the NP-15's
  speakers for the piano part at most.
* **Unknown:** whether a given host box accepts the NP-15, which presents MIDI and
  audio on the same USB connection. Buy from a seller that takes returns.

## Registers this project touches

Addresses are in the I/O page, as seen by a 6502 program on the MMU core.

### MIDI UART and SAM2695 (Wiki, Lib)

| Register | Address | Notes |
| --- | --- | --- |
| `MIDI_CTRL` (status) | `$DDA0` | Bit 1 = receive FIFO empty, bit 2 = transmit FIFO empty. The wiki's prose says bit 0 for receive; its table and f256lib both use bit 1 |
| `MIDI_FIFO` | `$DDA1` | Read: next received byte (removes it). Write: byte to the SAM2695 **and** the MIDI OUT socket |
| `MIDI_RXD` count | `$DDA2`-`$DDA3` | Bytes waiting; 12 bits valid |
| `MIDI_TXD` count | `$DDA4`-`$DDA5` | Bytes queued to send; 12 bits valid |

Consequences:

* **Use the count, not the status bit, to see whether bytes have come.** The sources
  disagree: f256lib and the wiki's table say bit 1 is "receive empty"; the wiki's prose
  and the Foenijs emulator say bit 0 is "data waiting" and bit 1 is about sending.
* **Input is polled.** No interrupt is documented. The receive FIFO holds up to 4095
  bytes, so nothing is lost between polls; the poll interval is only a latency question.
* **There is no hardware thru.** A key pressed on the MIDI keyboard makes no sound on
  the K2 unless the program writes the bytes back to `$DDA1`.
* **Echo and MIDI OUT are the same write.** If the keyboard is also cabled to the K2's
  MIDI OUT, echoing its notes sends them straight back to it. The settings need an
  "echo my playing" switch, and it must be off in that wiring.

### VS1053b (Wiki, Lib)

| Register | Address | Notes |
| --- | --- | --- |
| MIDI UART, same layout as above | `$DDB0`-`$DDB5` | Real-time MIDI to the VS1053b; needs its real-time MIDI plug-in loaded first (`vs1053bInitRTMIDI`) |
| SCI control / address / data | `$D700`-`$D703` | Chip registers (mode, volume, clock, plug-in load) |
| Stream FIFO count / data | `$D704`-`$D707` | Compressed audio (MP3 and others) is fed here |

### Others (Lib)

| Part | Addresses | Notes |
| --- | --- | --- |
| Case LCD | `$DD40`-`$DD44` | Command, data, 16-bit pixel (RGB565), control (reset, backlight) |
| Keyboard RGB LEDs | `$D6A7`-`$D6AF`, `$D6B3`-`$D6B5` | Power, media, lock, network; manual control enabled through `VKY_SYS0` |
| Timer 0 | interrupt bit `$10` in pending register 0 | 24-bit. f256lib's MIDI player assumes about 25.17 counts per microsecond (the pixel clock) - *confirm* on the K2 |
| Timer 1 | interrupt bit `$20` | Counts frames |
| VICKY master control | `$D000`-`$D001` | Layer enables, 60 / 70 Hz, text overlay, font set select |

## Things the hardware does not give us

* **No audio input.** Nothing on the spec or the panel takes sound in, so the coach
  cannot listen to an acoustic piano.
* **No USB host.** A USB-only MIDI keyboard needs an external USB-MIDI host adapter.
* **640x480 graphics is not yet known to be reachable** from the MMU core that the
  toolchain targets. The design works at 320x240 and treats 640x480 as an upgrade.
