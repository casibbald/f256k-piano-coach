#include "midi_parse.h"

void midi_parser_init(struct midi_parser *p)
{
	uint8_t i;

	p->status = p->have = p->data0 = p->in_sysex = p->pedal = 0;
	for (i = 0; i < 16; i++)
		p->held[i] = 0;
}

uint8_t midi_key_held(const struct midi_parser *p, uint8_t note)
{
	return (uint8_t)((p->held[(note & 127) >> 3] >> (note & 7)) & 1);
}

static uint8_t midi_message(struct midi_parser *p, uint8_t d0, uint8_t d1, struct midi_event *ev)
{
	uint8_t kind = p->status & 0xf0, bit = (uint8_t)(1u << (d0 & 7));

	ev->channel = p->status & 0x0f;
	ev->a = d0;
	ev->b = d1;
	if (kind == 0x90 && d1 != 0)
	{
		p->held[d0 >> 3] |= bit;
		ev->type = MIDI_EV_KEY_DOWN;
		return 1;
	}
	if (kind == 0x90 || kind == 0x80)
	{
		p->held[d0 >> 3] &= (uint8_t)~bit;
		ev->type = MIDI_EV_KEY_UP;
		ev->b = 0;
		return 1;
	}
	if (kind == 0xb0 && d0 == 64)
	{
		p->pedal = d1 >= 64;
		ev->type = MIDI_EV_PEDAL;
		ev->a = p->pedal;
		ev->b = 0;
		return 1;
	}
	return 0;
}

uint8_t midi_parse_byte(struct midi_parser *p, uint8_t byte, struct midi_event *ev)
{
	uint8_t kind;

	if (byte >= 0xf8)                         /* real time: not part of any message */
		return 0;
	if (byte >= 0xf0)                         /* system common */
	{
		p->in_sysex = byte == 0xf0;
		p->status = 0;
		p->have = 0;
		return 0;
	}
	if (byte >= 0x80)                         /* a channel message starts */
	{
		p->in_sysex = 0;
		p->status = byte;
		p->have = 0;
		return 0;
	}
	if (p->in_sysex || !p->status)            /* data nobody asked for */
		return 0;
	kind = p->status & 0xf0;
	if (kind == 0xc0 || kind == 0xd0)         /* program change, channel pressure: one data byte */
		return midi_message(p, byte, 0, ev);
	if (!p->have)
	{
		p->data0 = byte;
		p->have = 1;
		return 0;
	}
	p->have = 0;
	return midi_message(p, p->data0, byte, ev);
}
