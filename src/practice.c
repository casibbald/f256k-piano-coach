#include "practice.h"

static void practice_sound(struct practice *p, uint8_t what)
{
	uint8_t after = (uint8_t)((p->sound_in + 1) & (PRACTICE_SOUNDS - 1));

	if (after == p->sound_out)
		return;
	p->sounds[p->sound_in] = what;
	p->sound_in = after;
}

uint8_t practice_next_sound(struct practice *p)
{
	uint8_t what;

	if (p->sound_in == p->sound_out)
		return 0;
	what = p->sounds[p->sound_out];
	p->sound_out = (uint8_t)((p->sound_out + 1) & (PRACTICE_SOUNDS - 1));
	return what;
}

void practice_silence(struct practice *p)
{
	uint8_t i;

	for (i = 0; i < PRACTICE_VOICES; i++)
		if (p->voice_pitch[i])
		{
			practice_sound(p, (uint8_t)(p->voice_pitch[i] | 0x80));
			p->voice_pitch[i] = 0;
		}
}

/* The next notes of the hand being practised that start together. */
static void practice_ask(struct practice *p)
{
	const struct piece_event *e;

	p->n_want = p->left = 0;
	if (p->mode != PRACTICE_WAIT)
		return;
	for (; p->scan < p->n_events; p->scan++)
	{
		e = &p->events[p->scan];
		if (p->n_want && e->tick != p->want_tick)
			return;
		if (!(e->hand & p->hands) || p->n_want == PRACTICE_CHORD)
			continue;
		p->want_tick = e->tick;
		p->want_pitch[p->n_want] = e->pitch;
		p->want_hand[p->n_want] = e->hand;
		p->want_done[p->n_want] = 0;
		p->n_want++;
		p->left++;
	}
}

void practice_start(struct practice *p, const struct piece_event *events, uint16_t n_events, uint16_t end,
                    uint16_t ppq, uint32_t tempo_us, uint8_t mode, uint8_t hands)
{
	uint8_t i;

	p->events = events;
	p->n_events = n_events;
	p->end = end;
	p->mode = mode;
	p->hands = hands;
	p->any_octave = p->done = 0;
	clock_init(&p->clock, ppq, tempo_us);
	p->next = p->scan = p->want_tick = 0;
	p->sound_in = p->sound_out = 0;
	p->right = p->wrong = 0;
	for (i = 0; i < PRACTICE_VOICES; i++)
		p->voice_pitch[i] = 0;
	practice_ask(p);
}

static void practice_play(struct practice *p, const struct piece_event *e)
{
	uint8_t i;

	for (i = 0; i < PRACTICE_VOICES; i++)
		if (!p->voice_pitch[i])
		{
			p->voice_pitch[i] = e->pitch;
			p->voice_hand[i] = e->hand;
			p->voice_off[i] = (uint16_t)(e->tick + e->length - (e->length > 8 ? 4 : 0));   /* a repeated note is heard twice */
			practice_sound(p, e->pitch);
			return;
		}
}

void practice_frame(struct practice *p, uint32_t elapsed_us)
{
	const struct piece_event *e;
	uint32_t limit = p->left ? p->want_tick : p->end;
	uint8_t i;

	if (p->done)
		return;
	if (p->clock.tick < limit)
		clock_advance(&p->clock, elapsed_us);
	if (p->clock.tick > limit)
		clock_seek(&p->clock, limit);
	for (i = 0; i < PRACTICE_VOICES; i++)
		if (p->voice_pitch[i] && p->clock.tick >= p->voice_off[i])
		{
			practice_sound(p, (uint8_t)(p->voice_pitch[i] | 0x80));
			p->voice_pitch[i] = 0;
		}
	while (p->next < p->n_events)
	{
		e = &p->events[p->next];
		if (e->tick > p->clock.tick || (p->left && e->tick >= p->want_tick))
			break;                                /* what goes with the notes asked for comes when they are played */
		if (p->mode == PRACTICE_LISTEN || !(e->hand & p->hands))
			practice_play(p, e);
		p->next++;
	}
	if (!p->left && p->clock.tick >= p->end)
	{
		practice_silence(p);
		p->done = 1;
	}
}

static void practice_mark(struct practice *p, uint8_t i)
{
	p->want_done[i] = 1;
	p->right++;
	if (--p->left == 0)
		practice_ask(p);
}

uint8_t practice_key(struct practice *p, uint8_t midi)
{
	uint8_t i;

	if (!p->left)
		return 2;
	for (i = 0; i < p->n_want; i++)
		if (!p->want_done[i] && (p->any_octave ? midi % 12 == p->want_pitch[i] % 12 : midi == p->want_pitch[i]))
		{
			practice_mark(p, i);
			return 1;
		}
	p->wrong++;
	return 0;
}

uint8_t practice_letter(struct practice *p, uint8_t letter)
{
	static const uint8_t letter_at[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
	uint8_t i, pitch;

	if (!p->left)
		return 255;
	for (i = 0; i < p->n_want; i++)
	{
		pitch = p->want_pitch[i];
		if (!p->want_done[i] && letter_at[pitch % 12] == letter)
		{
			practice_mark(p, i);
			return pitch;
		}
	}
	p->wrong++;
	return 0;
}

uint8_t practice_accuracy(const struct practice *p)
{
	uint16_t all = (uint16_t)(p->right + p->wrong);

	return all ? (uint8_t)((uint32_t)p->right * 100 / all) : 0;
}
