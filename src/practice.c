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

static void practice_trouble(struct practice *p, uint32_t tick, uint8_t amount)
{
	uint16_t bar = (uint16_t)(tick / p->bar);

	if (bar < PRACTICE_BARS && p->trouble[bar] < 250)
		p->trouble[bar] += amount;
}

/* A clean slate for the marks and the score. */
static void practice_reset(struct practice *p)
{
	uint16_t i;

	for (i = 0; i < p->n_events; i++)
		p->marks[i] = 0;
	for (i = 0; i < PRACTICE_BARS; i++)
		p->trouble[i] = 0;
	for (i = 0; i < 5; i++)
		p->tally[i] = 0;
	p->right = p->wrong = 0;
	p->verdict = p->verdicts = 0;
	p->slowest = p->clock.scale;
}

/* Tempo: what became of a note.  0 takes it back, when it is going to be played again. */
static void practice_settle(struct practice *p, uint16_t i, uint8_t verdict)
{
	uint8_t was = (uint8_t)(p->marks[i] & 15);

	if (was)
	{
		p->tally[was]--;
		if (was == PRACTICE_MISSED)
			p->wrong--;
		else
			p->right--;
	}
	p->marks[i] = (uint8_t)((p->marks[i] & 0xf0) | verdict);
	if (!verdict)
		return;
	p->tally[verdict]++;
	if (verdict == PRACTICE_MISSED)
		p->wrong++;
	else
		p->right++;
	if (verdict != PRACTICE_ON_TIME)
		practice_trouble(p, p->events[i].tick, verdict == PRACTICE_MISSED ? 2 : 1);
	p->verdict = verdict;
	p->verdicts++;
}

/* The next notes of the hand being practised that start together. */
static void practice_due(struct practice *p);

static void practice_ask(struct practice *p)
{
	const struct piece_event *e;

	if (p->mode == PRACTICE_TEMPO)
	{
		practice_due(p);
		return;
	}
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

/* The same for Tempo, from the first note that is not settled. */
static void practice_due(struct practice *p)
{
	const struct piece_event *e;
	uint16_t i;

	p->n_want = p->left = 0;
	while (p->due < p->n_events && (!(p->events[p->due].hand & p->hands) || (p->marks[p->due] & 15)))
		p->due++;
	if (p->due == p->n_events || p->events[p->due].tick >= p->to)
		return;
	p->want_tick = p->events[p->due].tick;
	for (i = p->due; i < p->n_events && p->n_want < PRACTICE_CHORD; i++)
	{
		e = &p->events[i];
		if (e->tick != p->want_tick)
			break;
		if (!(e->hand & p->hands))
			continue;
		p->want_pitch[p->n_want] = e->pitch;
		p->want_hand[p->n_want] = e->hand;
		p->want_done[p->n_want] = (p->marks[i] & 15) != 0;
		p->left += !p->want_done[p->n_want];
		p->n_want++;
	}
}

void practice_speed(struct practice *p, uint8_t percent)
{
	clock_set_scale(&p->clock, percent);
	if (p->clock.scale < p->slowest)
		p->slowest = p->clock.scale;
	p->near_on = (uint16_t)(PRACTICE_ON_US * p->clock.ppq * p->clock.scale / (p->clock.tempo_us * 100));
	p->near_all = (uint16_t)(PRACTICE_NEAR_US * p->clock.ppq * p->clock.scale / (p->clock.tempo_us * 100));
}

void practice_start(struct practice *p, const struct piece_event *events, uint8_t *marks, uint16_t n_events, uint16_t end, uint16_t bar,
                    uint16_t ppq, uint32_t tempo_us, uint8_t mode, uint8_t hands)
{
	uint8_t i;

	p->events = events;
	p->marks = marks;
	p->n_events = n_events;
	p->end = end;
	p->bar = bar;
	p->mode = mode;
	p->hands = hands;
	p->any_octave = p->done = 0;
	clock_init(&p->clock, ppq, tempo_us);
	practice_speed(p, 100);
	p->want_tick = 0;
	p->sound_in = p->sound_out = 0;
	for (i = 0; i < PRACTICE_VOICES; i++)
		p->voice_pitch[i] = 0;
	p->metronome = p->click = p->flats = 0;
	p->beat_ticks = p->clock.ppq;
	practice_range(p, 0, end, 0);
}

void practice_range(struct practice *p, uint16_t from, uint16_t to, uint8_t loop)
{
	p->from = from;
	p->to = to;
	p->loop = loop;
	p->passes = p->last = 0;
	p->skipped = from != 0 || to != p->end;
	practice_reset(p);
	practice_seek(p, from, p->metronome || p->mode == PRACTICE_TEMPO);
}

void practice_unloop(struct practice *p)
{
	p->loop = 0;
	p->from = 0;
	p->to = p->end;
	p->skipped = 1;
	if (!p->left)
		practice_ask(p);
}

void practice_seek(struct practice *p, uint16_t tick, uint8_t count_in)
{
	uint16_t i;

	practice_silence(p);
	clock_seek(&p->clock, tick);
	p->sought = tick;
	p->moved = p->done = p->beat = 0;
	p->count = count_in ? p->bar : 0;
	p->beat_next = (uint32_t)tick + p->bar - p->count;
	for (p->next = 0; p->next < p->n_events && p->events[p->next].tick < tick; p->next++)
		;
	p->scan = p->due = p->next;
	if (p->mode == PRACTICE_TEMPO)
	{
		for (i = p->next; i < p->n_events; i++)
			practice_settle(p, i, 0);
		for (i = tick / p->bar; i < PRACTICE_BARS; i++)
			p->trouble[i] = 0;
	}
	practice_ask(p);
}

void practice_resume(struct practice *p)
{
	uint16_t start = (uint16_t)(p->clock.tick - p->clock.tick % p->bar);

	if (p->mode == PRACTICE_TEMPO && !p->done)
	{
		practice_seek(p, start < p->from ? p->from : start, 1);
		p->skipped = 1;
	}
}

void practice_step(struct practice *p, uint8_t forward)
{
	uint16_t low = p->loop ? p->from : 0, high = p->loop ? p->to : p->end;
	uint16_t tick = (uint16_t)p->clock.tick, start = (uint16_t)(tick - tick % p->bar);
	uint8_t count_in = p->mode == PRACTICE_TEMPO;

	if (forward)
	{
		if ((uint32_t)start + p->bar < high)
		{
			practice_seek(p, (uint16_t)(start + p->bar), count_in);
			p->skipped = 1;
		}
		return;
	}
	/* Back: to the start of this bar when well into it, else to the bar before.  Waiting
	 * for a bar's first note is still its start, however late in the bar that note comes. */
	if ((tick - start <= p->clock.ppq || (p->mode == PRACTICE_WAIT && p->sought == start && !p->moved)) && start > low)
		start = (uint16_t)(start - p->bar);
	practice_seek(p, start < low ? low : start, count_in);
	p->skipped |= count_in;                       /* (it takes back the mistakes made there) */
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
		p->beat = (uint8_t)(p->beat_next % p->bar / p->beat_ticks + 1);
		if (p->metronome || (p->count && p->mode == PRACTICE_TEMPO))
			p->click = p->beat == 1 ? 2 : 1;
		p->beat_next += p->beat_ticks;
	}
}

/* Tempo: the notes before this tick that nobody played. */
static void practice_miss(struct practice *p, uint32_t before)
{
	uint8_t missed = 0;

	for (; p->due < p->n_events && p->events[p->due].tick < before && p->events[p->due].tick < p->to; p->due++)
		if ((p->events[p->due].hand & p->hands) && !(p->marks[p->due] & 15) && p->mode == PRACTICE_TEMPO)
		{
			practice_settle(p, p->due, PRACTICE_MISSED);
			missed = 1;
		}
	if (missed)
		practice_due(p);
}

/* The marks of this time round, without the score: that has been read and cleared. */
static void practice_unmark(struct practice *p)
{
	uint16_t i;

	for (i = 0; i < p->n_events; i++)
		p->marks[i] &= 0xf0;
}

/* The end of the bars being repeated: once more from their start. */
static void practice_again(struct practice *p)
{
	uint8_t early;

	practice_miss(p, p->to);
	p->last = practice_accuracy(p);
	if (p->passes < 255)
		p->passes++;
	for (early = 0; early < 5; early++)
		p->tally[early] = 0;
	p->right = p->wrong = 0;
	practice_unmark(p);
	practice_seek(p, p->from, p->metronome);
	if (p->mode != PRACTICE_TEMPO)
		return;
	for (; p->due < p->n_events && p->events[p->due].tick < p->to; p->due++)
	{
		early = (uint8_t)(p->marks[p->due] >> 4);     /* its first notes may have been played already */
		if (early)
		{
			p->marks[p->due] = 0;
			practice_settle(p, p->due, early);
		}
	}
	p->due = p->next;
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
	uint8_t i, waiting = p->mode == PRACTICE_WAIT && p->left;
	uint32_t limit = waiting ? p->want_tick : p->to;
	uint16_t ticks;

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
		if (e->tick > p->clock.tick || e->tick >= p->to || (waiting && e->tick >= p->want_tick))
			break;                                /* what goes with the notes asked for comes when they are played */
		if (p->mode == PRACTICE_LISTEN || !(e->hand & p->hands))
			practice_play(p, e);
		p->next++;
	}
	if (p->mode == PRACTICE_TEMPO && p->clock.tick > p->near_all)
		practice_miss(p, p->clock.tick - p->near_all);
	if (!waiting && p->clock.tick >= p->to)
	{
		practice_silence(p);
		if (p->loop)
			practice_again(p);
		else
		{
			practice_miss(p, p->to);
			p->done = 1;
		}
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

uint8_t practice_name(uint8_t pitch, uint8_t flats)
{
	static const uint8_t letters[2][12] = { { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 }, { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 } };

	return letters[flats != 0][pitch % 12];
}

/* Is this the answer - a key, or the letter of one? */
static uint8_t practice_is(const struct practice *p, uint8_t pitch, uint8_t answer, uint8_t by_letter)
{
	if (by_letter)
		return practice_name(pitch, p->flats) == answer;
	return p->any_octave ? pitch % 12 == answer % 12 : pitch == answer;
}

static uint8_t practice_timing(const struct practice *p, int32_t late)
{
	if (late < -(int32_t)p->near_on)
		return PRACTICE_EARLY;
	return late > (int32_t)p->near_on ? PRACTICE_LATE : PRACTICE_ON_TIME;
}

/* Tempo: the answer belongs to the nearest note of its pitch that is still open.  The
 * pitch, 0 for a key that belongs to none, 255 when it does not matter. */
static uint8_t practice_in_time(struct practice *p, uint8_t answer, uint8_t by_letter)
{
	int32_t now = (int32_t)p->clock.tick - p->count, off, best_off = 0;
	uint16_t i, best = p->n_events;
	int32_t near_all = p->near_all;

	if (p->done)
		return 255;
	for (i = p->due; i < p->n_events && p->events[i].tick < p->to; i++)
	{
		off = now - p->events[i].tick;
		if (off < -near_all)
			break;
		if (!(p->events[i].hand & p->hands) || (p->marks[i] & 15) || !practice_is(p, p->events[i].pitch, answer, by_letter))
			continue;
		if (best == p->n_events || (off < 0 ? -off : off) < (best_off < 0 ? -best_off : best_off))
		{
			best = i;
			best_off = off;
		}
	}
	if (best < p->n_events)
	{
		practice_settle(p, best, practice_timing(p, best_off));
		practice_due(p);
		return p->events[best].pitch;
	}
	if (p->count)
		return 255;                           /* trying a key during the count-in */
	if (p->loop && !p->metronome)                 /* a little early for the first notes of the next time round? */
		for (i = 0; i < p->n_events && p->events[i].tick < p->to; i++)
		{
			if (p->events[i].tick < p->from)
				continue;
			off = now - p->to - (p->events[i].tick - p->from);
			if (off < -near_all)
				break;
			if (!(p->events[i].hand & p->hands) || (p->marks[i] & 0xf0) || !practice_is(p, p->events[i].pitch, answer, by_letter))
				continue;
			p->marks[i] |= (uint8_t)(practice_timing(p, off) << 4);
			return p->events[i].pitch;
		}
	p->tally[PRACTICE_EXTRA]++;
	p->wrong++;
	practice_trouble(p, p->clock.tick, 2);
	return 0;
}

static uint8_t practice_answer(struct practice *p, uint8_t answer, uint8_t by_letter)
{
	uint8_t i, pitch;

	if (p->mode == PRACTICE_TEMPO)
		return practice_in_time(p, answer, by_letter);
	if (!practice_asking(p))
		return 255;
	for (i = 0; i < p->n_want; i++)
	{
		pitch = p->want_pitch[i];
		if (!p->want_done[i] && practice_is(p, pitch, answer, by_letter))
		{
			practice_mark(p, i);
			return pitch;
		}
	}
	p->wrong++;
	practice_trouble(p, p->want_tick, 2);
	return 0;
}

uint8_t practice_key(struct practice *p, uint8_t midi)
{
	uint8_t pitch = practice_answer(p, midi, 0);

	return pitch == 255 ? 2 : pitch != 0;
}

uint8_t practice_letter(struct practice *p, uint8_t letter)
{
	return practice_answer(p, letter, 1);
}

uint8_t practice_accuracy(const struct practice *p)
{
	uint32_t all = (uint32_t)p->right + p->wrong, good = p->right;

	if (!all)
		return 0;
	if (p->mode == PRACTICE_TEMPO)
		return (uint8_t)((good + p->tally[PRACTICE_ON_TIME]) * 50 / all);
	return (uint8_t)(good * 100 / all);
}

/* Knowing the notes is worth one star; the others are for playing them in time, and the
 * third for doing so at full speed. */
uint8_t practice_stars(const struct practice *p)
{
	uint8_t accuracy = practice_accuracy(p);

	if (p->mode != PRACTICE_TEMPO)
		return accuracy >= 90;
	if (accuracy >= 95 && p->slowest >= 100)
		return 3;
	return accuracy >= 85 ? 2 : accuracy >= 70;
}

uint8_t practice_worst(const struct practice *p, uint8_t bars[PRACTICE_WORST])
{
	uint8_t n, i, k, best;

	for (n = 0; n < PRACTICE_WORST; n++)
	{
		best = PRACTICE_BARS;
		for (i = 0; i < PRACTICE_BARS; i++)
		{
			for (k = 0; k < n && bars[k] != i + 1; k++)
				;
			if (k == n && p->trouble[i] && (best == PRACTICE_BARS || p->trouble[i] > p->trouble[best]))
				best = i;
		}
		if (best == PRACTICE_BARS)
			break;
		bars[n] = (uint8_t)(best + 1);
	}
	return n;
}
