#include "drill.h"

#define X_ENTER      (DRILL_ENTER_X * 8)
#define X_LINE       (DRILL_LINE_X * 8)
#define X_REST       (DRILL_REST_X * 8)
#define X_GAP        (DRILL_GAP * 8)

#define SPEED_MIN    3          /* eighths of a pixel a frame: 22 pixels a second */
#define SPEED_START  5
#define SPEED_MAX    14         /* 105 pixels a second: about two and a half seconds on the screen */
#define SPEED_CALM   48         /* a Calm note slides to its place in under half a second */
#define STREAK_UP    5          /* right answers in a row before Flow speeds up */

#define T_RIGHT      14         /* frames a mark stays */
#define T_WRONG      18
#define T_MISSED     70

#define W_START      4
#define W_MAX        12
#define QUICK        120        /* frames: a right answer sooner than this makes the note rarer */

#define NONE         0xff

const struct drill_level drill_levels[DRILL_LEVELS] = {
	{ "Right hand: C D E F G", { 60, 1 }, { 67, 0 } },      /* C4-G4 */
	{ "Left hand: C D E F G",  { 1, 48 }, { 0, 55 } },      /* C3-G3 */
	{ "Treble staff",          { 64, 1 }, { 77, 0 } },      /* E4-F5: the lines and spaces */
	{ "Bass staff",            { 1, 43 }, { 0, 57 } },      /* G2-A3 */
	{ "Both staves",           { 60, 41 }, { 79, 60 } },    /* C4-G5, F2-C4 */
	{ "Ledger lines",          { 57, 36 }, { 84, 64 } },    /* A3-C6, C2-E4 */
};

static const uint8_t letter_of[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
static const uint8_t is_white[12]  = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };

uint8_t drill_letter(uint8_t midi)
{
	return letter_of[midi % 12];
}

int8_t drill_staff_step(uint8_t midi, uint8_t clef)
{
	int8_t n = (int8_t)((midi / 12) * 7 + letter_of[midi % 12]);

	return (int8_t)(n - (clef == DRILL_TREBLE ? 37 : 25));   /* bottom line: E4, or G2 */
}

uint8_t drill_ledgers(int8_t step, int8_t *first)
{
	if (step <= -2)
	{
		*first = -2;
		return (uint8_t)((-step) / 2);
	}
	if (step >= 10)
	{
		*first = 10;
		return (uint8_t)((step - 8) / 2);
	}
	*first = 0;
	return 0;
}

static uint16_t drill_random(struct drill *d)
{
	uint16_t x = d->rng;

	x ^= (uint16_t)(x << 7);
	x ^= (uint16_t)(x >> 9);
	x ^= (uint16_t)(x << 8);
	d->rng = x;
	return x;
}

static void drill_add_range(struct drill *d, uint8_t lo, uint8_t hi, uint8_t clef)
{
	uint8_t m;

	if (lo > hi)
		return;
	for (m = lo; m <= hi; m++)
		if (is_white[m % 12] && d->n_cand < DRILL_CANDS)
		{
			d->cand_midi[d->n_cand] = m;
			d->cand_clef[d->n_cand] = clef;
			d->weight[d->n_cand] = W_START;
			d->n_cand++;
		}
}

void drill_start(struct drill *d, uint8_t level, uint8_t pace, uint16_t seed)
{
	const struct drill_level *l;
	uint8_t i;

	if (level >= DRILL_LEVELS)
		level = DRILL_LEVELS - 1;
	l = &drill_levels[level];
	for (i = 0; i < DRILL_SLOTS; i++)
		d->notes[i].state = DRILL_EMPTY;
	for (i = 0; i < 16; i++)
		d->rt_hist[i] = 0;
	d->level = level;
	d->pace = pace;
	d->n_cand = 0;
	drill_add_range(d, l->lo[DRILL_TREBLE], l->hi[DRILL_TREBLE], DRILL_TREBLE);
	drill_add_range(d, l->lo[DRILL_BASS], l->hi[DRILL_BASS], DRILL_BASS);
	d->last = NONE;
	d->last_value = DRILL_WHOLE;
	d->speed = SPEED_START;
	d->streak = d->resolved = d->done = d->hinted = d->events = d->event_midi = 0;
	d->rng = seed ? seed : 0x2f6b;
	d->right = d->wrong = d->missed = 0;
	d->frames = 0;
}

/* The next note: any but the one before, the ones that went badly more often. */
static uint8_t drill_pick(struct drill *d)
{
	uint16_t total = 0, r;
	uint8_t i;

	for (i = 0; i < d->n_cand; i++)
		if (i != d->last || d->n_cand == 1)
			total += d->weight[i];
	r = drill_random(d) % total;
	for (i = 0; i < d->n_cand; i++)
	{
		if (i == d->last && d->n_cand > 1)
			continue;
		if (r < d->weight[i])
			break;
		r -= d->weight[i];
	}
	d->last = i;
	return i;
}

static void drill_spawn(struct drill *d)
{
	struct drill_note *n;
	uint8_t i, c;

	for (i = 0; i < DRILL_SLOTS; i++)
		if (d->notes[i].state == DRILL_EMPTY)
			break;
	if (i == DRILL_SLOTS)
		return;
	n = &d->notes[i];
	c = drill_pick(d);
	n->state = DRILL_COMING;
	n->cand = c;
	n->midi = d->cand_midi[c];
	n->clef = d->cand_clef[c];
	d->last_value = (uint8_t)((d->last_value + 1 + drill_random(d) % 3) & 3);   /* any but the one before */
	n->value = d->last_value;
	n->timer = 0;
	n->x = X_ENTER;
	n->age = 0;
}

/* The note an answer is for: the one furthest along that still wants one. */
static uint8_t drill_front(const struct drill *d)
{
	uint8_t i, best = NONE;

	for (i = 0; i < DRILL_SLOTS; i++)
		if ((d->notes[i].state == DRILL_COMING || d->notes[i].state == DRILL_WRONG)
		    && (best == NONE || d->notes[i].x < d->notes[best].x))
			best = i;
	return best;
}

static void drill_harder(struct drill *d, uint8_t cand)
{
	d->weight[cand] = (uint8_t)(d->weight[cand] + 3 > W_MAX ? W_MAX : d->weight[cand] + 3);
	d->streak = 0;
}

static void drill_answered(struct drill *d, uint8_t i, uint8_t ok)
{
	struct drill_note *n = &d->notes[i];
	uint8_t slow;

	if (!ok)
	{
		n->state = DRILL_WRONG;
		n->timer = T_WRONG;
		d->wrong++;
		drill_harder(d, n->cand);
		d->events |= DRILL_EV_WRONG;
		return;
	}
	n->state = DRILL_RIGHT;
	n->timer = T_RIGHT;
	d->right++;
	d->resolved++;
	slow = (uint8_t)(n->age / 15 > 15 ? 15 : n->age / 15);
	if (d->rt_hist[slow] != 255)
		d->rt_hist[slow]++;
	if (n->age < QUICK && d->weight[n->cand] > 1)
		d->weight[n->cand]--;
	if (++d->streak >= STREAK_UP)
	{
		d->streak = 0;
		if (d->speed < SPEED_MAX)
			d->speed++;
	}
	d->events |= DRILL_EV_RIGHT;
	d->event_midi = n->midi;
}

void drill_answer_letter(struct drill *d, uint8_t letter)
{
	uint8_t i = drill_front(d);

	if (i != NONE && !d->done)
		drill_answered(d, i, drill_letter(d->notes[i].midi) == letter);
}

void drill_answer_key(struct drill *d, uint8_t midi)
{
	uint8_t i = drill_front(d);

	if (i != NONE && !d->done)
		drill_answered(d, i, d->any_octave ? midi % 12 == d->notes[i].midi % 12 : midi == d->notes[i].midi);
}

uint8_t drill_hint(struct drill *d)
{
	uint8_t i = drill_front(d);

	if (i == NONE || d->done)
		return DRILL_NO_HINT;
	d->hinted = 1;
	return drill_letter(d->notes[i].midi);
}

uint8_t drill_take_events(struct drill *d)
{
	uint8_t e = d->events;

	d->events = 0;
	return e;
}

void drill_tick(struct drill *d)
{
	struct drill_note *n;
	uint8_t i, held = 0, waiting = 0, shown = 0;
	int16_t newest = 0;

	if (d->done)
		return;
	d->frames++;
	for (i = 0; i < DRILL_SLOTS; i++)
		if (d->notes[i].state == DRILL_MISSED)
			held = 1;                         /* everything stands still while a missed note is shown */
	for (i = 0; i < DRILL_SLOTS; i++)
	{
		n = &d->notes[i];
		if (n->state == DRILL_EMPTY)
			continue;
		if (n->state == DRILL_RIGHT || n->state == DRILL_MISSED)
		{
			if (--n->timer == 0)
				n->state = DRILL_EMPTY;
			else
				shown++;
			continue;
		}
		if (n->state == DRILL_WRONG && --n->timer == 0)
			n->state = DRILL_COMING;
		if (n->age != 0xffff)
			n->age++;
		if (d->pace == DRILL_CALM)
		{
			if (n->x > X_REST)
				n->x = (int16_t)(n->x - SPEED_CALM < X_REST ? X_REST : n->x - SPEED_CALM);
		}
		else if (!held)
		{
			n->x = (int16_t)(n->x - d->speed);
			if (n->x <= X_LINE)
			{
				n->x = X_LINE;
				n->state = DRILL_MISSED;
				n->timer = T_MISSED;
				d->missed++;
				d->resolved++;
				drill_harder(d, n->cand);
				d->speed = (uint8_t)(d->speed < SPEED_MIN + 2 ? SPEED_MIN : d->speed - 2);
				d->events |= DRILL_EV_MISSED;
				d->event_midi = n->midi;
				shown++;
				continue;
			}
		}
		waiting++;
		if (n->x > newest)
			newest = n->x;
	}
	if (d->resolved + waiting < DRILL_SESSION)
	{
		if (d->pace == DRILL_CALM ? !waiting && !shown : !held && (!waiting || newest <= X_ENTER - X_GAP))
			drill_spawn(d);
	}
	else if (!waiting && !shown)
	{
		d->done = 1;
		d->events |= DRILL_EV_DONE;
	}
}

uint8_t drill_accuracy(const struct drill *d)
{
	uint16_t all = (uint16_t)(d->right + d->wrong + d->missed);

	return all ? (uint8_t)((uint32_t)d->right * 100 / all) : 0;
}

uint16_t drill_per_minute(const struct drill *d)
{
	return d->frames ? (uint16_t)((uint32_t)d->right * 3600 / d->frames) : 0;
}

uint16_t drill_median_ms(const struct drill *d)
{
	uint16_t seen = 0;
	uint8_t i;

	for (i = 0; i < 16; i++)
	{
		seen += d->rt_hist[i];
		if (seen * 2 >= d->right && seen)
			return (uint16_t)(i * 250 + 125);
	}
	return 0;
}

uint8_t drill_passed(const struct drill *d)
{
	return d->done && !d->hinted && drill_accuracy(d) >= DRILL_PASS;
}
