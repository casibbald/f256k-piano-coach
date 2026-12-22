/* midi_parse.c against byte streams a keyboard can send. */
#include "check.h"
#include "../src/midi_parse.h"

static struct midi_parser p;
static struct midi_event got[32];
static int n_got;

static void feed(const uint8_t *bytes, int n)
{
	struct midi_event ev;
	int i;

	n_got = 0;
	for (i = 0; i < n; i++)
		if (midi_parse_byte(&p, bytes[i], &ev) && n_got < 32)
			got[n_got++] = ev;
}

#define FEED(...) do { static const uint8_t b[] = { __VA_ARGS__ }; feed(b, (int)sizeof b); } while (0)

int main(void)
{
	midi_parser_init(&p);

	FEED(0x90, 60, 100);                              /* note on */
	CHECK(n_got == 1 && got[0].type == MIDI_EV_KEY_DOWN && got[0].a == 60 && got[0].b == 100 && got[0].channel == 0);
	CHECK(midi_key_held(&p, 60) && !midi_key_held(&p, 61));

	FEED(0x80, 60, 64);                               /* note off */
	CHECK(n_got == 1 && got[0].type == MIDI_EV_KEY_UP && got[0].a == 60);
	CHECK(!midi_key_held(&p, 60));

	FEED(0x93, 60, 90, 64, 80, 67, 70);               /* a chord under running status, channel 4 */
	CHECK(n_got == 3 && got[2].type == MIDI_EV_KEY_DOWN && got[2].a == 67 && got[2].channel == 3);
	CHECK(midi_key_held(&p, 60) && midi_key_held(&p, 64) && midi_key_held(&p, 67));

	FEED(60, 0, 64, 0, 67, 0);                        /* still running: velocity 0 is note off */
	CHECK(n_got == 3 && got[0].type == MIDI_EV_KEY_UP && got[1].a == 64 && got[2].type == MIDI_EV_KEY_UP);
	CHECK(!midi_key_held(&p, 60) && !midi_key_held(&p, 64) && !midi_key_held(&p, 67));

	FEED(0x90, 0xfe, 72, 0xf8, 0xfe, 99);             /* active sensing and clock inside a message */
	CHECK(n_got == 1 && got[0].type == MIDI_EV_KEY_DOWN && got[0].a == 72 && got[0].b == 99);

	FEED(0xfe, 0xfe, 72, 0);                          /* ... and they leave running status alone */
	CHECK(n_got == 1 && got[0].type == MIDI_EV_KEY_UP && got[0].a == 72);

	FEED(0xf0, 0x43, 0x10, 60, 0xf7, 60, 100);        /* system exclusive: skipped, and running status is gone after it */
	CHECK(n_got == 0);
	FEED(0xf0, 0x43, 0x12, 60, 100, 0xf7, 0x90, 61, 100);
	CHECK(n_got == 1 && got[0].a == 61);
	FEED(0x80, 61, 0);
	FEED(0xf0, 0x43, 0x12, 0x90, 62, 100);            /* a status byte ends an unfinished one */
	CHECK(n_got == 1 && got[0].a == 62);
	FEED(0x80, 62, 0);

	FEED(0xb0, 64, 127, 64, 0);                       /* sustain pedal down, up */
	CHECK(n_got == 2 && got[0].type == MIDI_EV_PEDAL && got[0].a == 1 && got[1].a == 0 && !p.pedal);

	FEED(0xb0, 7, 100, 0xc0, 5, 6, 0xd0, 40);         /* volume, program changes, pressure: nothing to do */
	CHECK(n_got == 0);

	FEED(0x90, 60, 0x91, 62, 100);                    /* a message cut short by the next status */
	CHECK(n_got == 1 && got[0].a == 62 && got[0].channel == 1);
	CHECK(!midi_key_held(&p, 60) && midi_key_held(&p, 62));

	FEED(0xf1, 0x10, 62, 0);                          /* system common ends running status: these data bytes are no message */
	CHECK(n_got == 0 && midi_key_held(&p, 62));

	FEED(0x90, 0, 1, 127, 127, 0x80, 127, 0);         /* the ends of the range */
	CHECK(n_got == 3 && midi_key_held(&p, 0) && !midi_key_held(&p, 127));

	CHECK_DONE("midi_parse");
}
