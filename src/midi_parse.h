/* MIDI bytes in, key events out.  Portable: nothing here knows the machine. */
#ifndef PC_MIDI_PARSE_H
#define PC_MIDI_PARSE_H

#include <stdint.h>

#define MIDI_EV_KEY_DOWN  1     /* a = note 0..127, b = velocity 1..127 */
#define MIDI_EV_KEY_UP    2     /* a = note */
#define MIDI_EV_PEDAL     3     /* a = 1 sustain pedal down, 0 up */

struct midi_event
{
	uint8_t type;               /* MIDI_EV_* */
	uint8_t channel;            /* 0..15, as sent */
	uint8_t a, b;
};

struct midi_parser
{
	uint8_t status;             /* the running status, 0 = none */
	uint8_t have;               /* data bytes of the current message already in data0 */
	uint8_t data0;
	uint8_t in_sysex;
	uint8_t pedal;              /* 1 while the sustain pedal is down */
	uint8_t held[16];           /* one bit per note: down now, on any channel */
};

void    midi_parser_init(struct midi_parser *p);

/* Takes the next byte off the wire.  Returns 1 and fills *ev when that byte completed
 * a message this program acts on, else 0.
 *   - running status is followed;
 *   - real-time bytes ($F8-$FF) are dropped wherever they arrive, even inside a message;
 *   - system exclusive is skipped up to $F7; other system common bytes end running status;
 *   - a note-on with velocity 0 is a note-off. */
uint8_t midi_parse_byte(struct midi_parser *p, uint8_t byte, struct midi_event *ev);

uint8_t midi_key_held(const struct midi_parser *p, uint8_t note);

#endif
