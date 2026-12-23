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
		if (e->tick >= p->to || (p->n_want && e->tick != p->want_tick))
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

void practice_start(struct practice *p, const struct piece_event *events, uint16_t n_events, uint16_t end, uint16_t bar,
                    uint16_t ppq, uint32_t tempo_us, uint8_t mode, uint8_t hands)
{
	uint8_t i;

	p->events = events;
	p->n_events = n_events;
	p->end = end;
	p->bar = bar;
	p->mode = mode;
	p->hands = hands;
	p->any_octave = p->done = 0;
	clock_init(&p->clock, ppq, tempo_us);
	p->want_tick = 0;
	p->sound_in = p->sound_out = 0;
	p->right = p->wrong = 0;
	for (i = 0; i < PRACTICE_VOICES; i++)
		p->voice_pitch[i] = 0;
	p->metronome = p->click = 0;
	practice_range(p, 0, end, 0);
}

void practice_range(struct practice *p, uint16_t from, uint16_t to, uint8_t loop)
{
	p->from = from;
	p->to = to;
	p->loop = loop;
	p->passes = p->last = 0;
	practice_seek(p, from, p->metronome);
}

void practice_unloop(struct practice *p)
{
	p->loop = 0;
	p->from = 0;
	p->to = p->end;
	if (!p->left)
		practice_ask(p);
}

void practice_seek(struct practice *p, uint16_t tick, uint8_t count_in)
{
	practice_silence(p);
	clock_seek(&p->clock, tick);
	p->sought = tick;
	p->moved = p->done = p->beat = 0;
	p->count = count_in ? p->bar : 0;
	p->beat_next = (uint32_t)tick + p->bar - p->count;
	for (p->next = 0; p->next < p->n_events && p->events[p->next].tick < tick; p->next++)
		;
	p->scan = p->next;
	practice_ask(p);
}

void practice_step(struct practice *p, uint8_t forward)
{
	uint16_t low = p->loop ? p->from : 0, high = p->loop ? p->to : p->end;
	uint16_t tick = (uint16_t)p->clock.tick, start = (uint16_t)(tick - tick % p->bar);

	if (forward)
	{
		if ((uint32_t)start + p->bar < high)
			practice_seek(p, (uint16_t)(start + p->bar), 0);
		return;
	}
	/* Back: to the start of this bar when well into it, else to the bar before.  Waiting
	 * for a bar's first note is still its start, however late in the bar that note comes. */
	if ((tick - start <= p->clock.ppq || (p->mode == PRACTICE_WAIT && p->sought == start && !p->moved)) && start > low)
		start = (uint16_t)(start - p->bar);
	practice_seek(p, start < low ? low : start, 0);
}

uint8_t practice_click(struct practice *p)
{
	uint8_t click = p->click;

	p->click = 0;
	return click;
}

static void practice_beats(struct practice *p)
{
	uint32_t at = p->clock.tick + p->bar - p->count;

	if (p->clock.tick >= p->to)
		return;                               /* that beat is the first of the next time round */
	while (p->beat_next <= at)
	{
		p->beat = (uint8_t)(p->beat_next % p->bar / p->clock.ppq + 1);
		if (p->metronome)
			p->click = p->beat == 1 ? 2 : 1;
		p->beat_next += p->clock.ppq;
	}
}

/* The end of the bars being repeated: once more from their start. */
static void practice_again(struct practice *p)
{
	p->last = practice_accuracy(p);
	if (p->passes < 255)
		p->passes++;
	p->right = p->wrong = 0;
	practice_seek(p, p->from, p->metronome);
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
	uint32_t limit = p->left ? p->want_tick : p->to;
	uint16_t ticks;
	uint8_t i;

	if (p->done)
		return;
	if (p->count)
	{
		ticks = (uint16_t)clock_advance(&p->clock, elapsed_us);
		if (ticks < p->count)
		{
			p->clock.tick -= ticks;
			p->count -= ticks;
			practice_beats(p);
			return;
		}
		p->clock.tick -= p->count;
		p->count = 0;
	}
	else if (p->clock.tick < limit)
		clock_advance(&p->clock, elapsed_us);
	if (p->clock.tick > limit)
		clock_seek(&p->clock, limit);
	practice_beats(p);
	for (i = 0; i < PRACTICE_VOICES; i++)
		if (p->voice_pitch[i] && p->clock.tick >= p->voice_off[i])
		{
			practice_sound(p, (uint8_t)(p->voice_pitch[i] | 0x80));
			p->voice_pitch[i] = 0;
		}
	while (p->next < p->n_events)
	{
		e = &p->events[p->next];
		if (e->tick > p->clock.tick || e->tick >= p->to || (p->left && e->tick >= p->want_tick))
			break;                                /* what goes with the notes asked for comes when they are played */
		if (p->mode == PRACTICE_LISTEN || !(e->hand & p->hands))
			practice_play(p, e);
		p->next++;
	}
	if (!p->left && p->clock.tick >= p->to)
	{
		practice_silence(p);
		if (p->loop)
			practice_again(p);
		else
			p->done = 1;
	}
}

static void practice_mark(struct practice *p, uint8_t i)
{
	p->want_done[i] = 1;
	p->right++;
	p->moved = 1;
	p->count = 0;                                 /* the player has started: so does the music */
	if (--p->left == 0)
		practice_ask(p);
}

/* Is anything being asked for?  While bars are repeated without a count-in, the first note
 * of the next time round may come a little before this time is over. */
static uint8_t practice_asking(struct practice *p)
{
	if (!p->left && p->mode == PRACTICE_WAIT && p->loop && !p->metronome && p->to - p->clock.tick <= p->clock.ppq / 2)
		practice_again(p);
	return p->left;
}

uint8_t practice_key(struct practice *p, uint8_t midi)
{
	uint8_t i;

	if (!practice_asking(p))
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

	if (!practice_asking(p))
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
