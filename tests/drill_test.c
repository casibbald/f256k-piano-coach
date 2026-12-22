/* drill.c: the Note Trainer's rules, played through without a machine. */
#include "check.h"
#include "../src/drill.h"

static struct drill d;

/* Answers every note as soon as it is the one in front: rightly, or with the wrong letter first. */
static void play(uint8_t level, uint8_t pace, int wrong_first, int by_key)
{
	uint32_t guard = 0;
	uint8_t i, front, seen_wrong[DRILL_SLOTS] = { 0 };

	drill_start(&d, level, pace, 1234);
	while (!d.done && ++guard < 200000ul)
	{
		drill_tick(&d);
		front = 0xff;
		for (i = 0; i < DRILL_SLOTS; i++)
			if ((d.notes[i].state == DRILL_COMING || d.notes[i].state == DRILL_WRONG)
			    && (front == 0xff || d.notes[i].x < d.notes[front].x))
				front = i;
		if (front == 0xff || d.notes[front].age < 20)
			continue;
		if (wrong_first && !seen_wrong[front])
		{
			seen_wrong[front] = 1;
			drill_answer_letter(&d, (uint8_t)((drill_letter(d.notes[front].midi) + 1) % 7));
			continue;
		}
		seen_wrong[front] = 0;
		if (by_key)
			drill_answer_key(&d, d.notes[front].midi);
		else
			drill_answer_letter(&d, drill_letter(d.notes[front].midi));
	}
}

int main(void)
{
	int8_t first;
	uint8_t level, i, last, repeats, value, values = 0;
	uint32_t n;

	/* where notes are written */
	CHECK(drill_letter(60) == 0 && drill_letter(62) == 1 && drill_letter(71) == 6 && drill_letter(72) == 0);
	CHECK(drill_staff_step(64, DRILL_TREBLE) == 0);       /* E4: bottom line */
	CHECK(drill_staff_step(60, DRILL_TREBLE) == -2);      /* middle C: one ledger line below */
	CHECK(drill_staff_step(77, DRILL_TREBLE) == 8);       /* F5: top line */
	CHECK(drill_staff_step(84, DRILL_TREBLE) == 12);      /* C6: second ledger line above */
	CHECK(drill_staff_step(43, DRILL_BASS) == 0);         /* G2 */
	CHECK(drill_staff_step(57, DRILL_BASS) == 8);         /* A3 */
	CHECK(drill_staff_step(60, DRILL_BASS) == 10);        /* middle C: one ledger line above */
	CHECK(drill_staff_step(36, DRILL_BASS) == -4);        /* C2 */
	CHECK(drill_ledgers(0, &first) == 0 && drill_ledgers(8, &first) == 0 && drill_ledgers(-1, &first) == 0
	      && drill_ledgers(9, &first) == 0);
	CHECK(drill_ledgers(-2, &first) == 1 && first == -2);
	CHECK(drill_ledgers(-3, &first) == 1 && drill_ledgers(-4, &first) == 2);
	CHECK(drill_ledgers(10, &first) == 1 && first == 10);
	CHECK(drill_ledgers(11, &first) == 1 && drill_ledgers(12, &first) == 2);

	/* what each level draws from */
	drill_start(&d, 0, DRILL_CALM, 1);
	CHECK(d.n_cand == 5 && d.cand_midi[0] == 60 && d.cand_midi[4] == 67 && d.cand_clef[0] == DRILL_TREBLE);
	drill_start(&d, 1, DRILL_CALM, 1);
	CHECK(d.n_cand == 5 && d.cand_midi[0] == 48 && d.cand_clef[4] == DRILL_BASS);
	drill_start(&d, 2, DRILL_CALM, 1);
	CHECK(d.n_cand == 9);                                 /* five lines, four spaces */
	for (level = 0; level < DRILL_LEVELS; level++)
	{
		drill_start(&d, level, DRILL_CALM, 1);
		CHECK(d.n_cand >= 5 && d.n_cand <= DRILL_CANDS);
		for (i = 0; i < d.n_cand; i++)                    /* never more than two ledger lines */
			CHECK(drill_ledgers(drill_staff_step(d.cand_midi[i], d.cand_clef[i]), &first) <= 2);
	}
	drill_start(&d, 5, DRILL_CALM, 1);
	CHECK(d.n_cand == 34);

	/* a perfect drill, both paces, every level */
	for (level = 0; level < DRILL_LEVELS; level++)
	{
		play(level, DRILL_CALM, 0, 0);
		CHECK(d.done && d.right == DRILL_SESSION && d.wrong == 0 && d.missed == 0);
		CHECK(drill_accuracy(&d) == 100 && drill_passed(&d));
		play(level, DRILL_FLOW, 0, 1);
		CHECK(d.done && d.right == DRILL_SESSION && d.missed == 0 && drill_passed(&d));
		CHECK(d.speed > 5);                               /* it sped up */
		CHECK(drill_per_minute(&d) > 20 && drill_median_ms(&d) >= 125 && drill_median_ms(&d) <= 1000);
	}

	/* every note wrong once, then right: half the answers were right */
	play(4, DRILL_CALM, 1, 0);
	CHECK(d.done && d.right == DRILL_SESSION && d.wrong == DRILL_SESSION);
	CHECK(drill_accuracy(&d) == 50 && !drill_passed(&d));

	/* nobody at the keys: Flow misses every note and slows right down; Calm waits for ever */
	drill_start(&d, 0, DRILL_FLOW, 99);
	for (n = 0; n < 200000ul && !d.done; n++)
		drill_tick(&d);
	CHECK(d.done && d.missed == DRILL_SESSION && d.right == 0 && d.speed == 3);
	CHECK(drill_accuracy(&d) == 0 && drill_per_minute(&d) == 0 && drill_median_ms(&d) == 0);
	drill_start(&d, 0, DRILL_CALM, 99);
	for (n = 0; n < 5000; n++)
		drill_tick(&d);
	CHECK(!d.done && d.missed == 0 && d.notes[0].state == DRILL_COMING && d.notes[0].x == DRILL_REST_X * 8);

	/* a played key has to be the right key - or, when asked, only the right name */
	drill_start(&d, 0, DRILL_CALM, 5);
	d.any_octave = 0;
	drill_tick(&d);
	drill_answer_key(&d, (uint8_t)(d.notes[0].midi + 12));
	CHECK(d.wrong == 1 && (drill_take_events(&d) & DRILL_EV_WRONG) && drill_take_events(&d) == 0);
	d.any_octave = 1;
	drill_answer_key(&d, (uint8_t)(d.notes[0].midi + 12));
	CHECK(d.right == 1 && (drill_take_events(&d) & DRILL_EV_RIGHT) && d.event_midi == d.notes[0].midi);
	d.any_octave = 0;

	/* a hint names the note in front, and a drill that used one does not pass */
	drill_start(&d, 4, DRILL_CALM, 9);
	CHECK(drill_hint(&d) == DRILL_NO_HINT && !d.hinted);
	for (n = 0; n < 100000ul && !d.done; n++)
	{
		drill_tick(&d);
		i = drill_hint(&d);
		if (i != DRILL_NO_HINT)
			drill_answer_letter(&d, i);
	}
	CHECK(d.done && d.wrong == 0 && drill_accuracy(&d) == 100 && d.hinted && !drill_passed(&d));
	drill_start(&d, 4, DRILL_CALM, 9);
	CHECK(!d.hinted);

	/* the same note never comes twice running, and a note that went badly comes more often */
	drill_start(&d, 0, DRILL_CALM, 77);
	last = 0xff;
	value = DRILL_WHOLE;
	repeats = 0;
	for (n = 0; n < 4000 && !d.done; n++)
	{
		drill_tick(&d);
		if (d.notes[0].state == DRILL_COMING && d.notes[0].age == 1)
		{
			repeats += d.notes[0].midi == last;
			last = d.notes[0].midi;
			repeats += d.notes[0].value == value;
			value = d.notes[0].value;
			values |= (uint8_t)(1u << value);
		}
		if (d.notes[0].state == DRILL_COMING && d.notes[0].age > 10)
			drill_answer_letter(&d, drill_letter(d.notes[0].midi));
	}
	CHECK(d.done && repeats == 0 && values == 0x0f);      /* and all four note shapes turn up */
	drill_start(&d, 0, DRILL_CALM, 77);
	drill_tick(&d);
	i = d.notes[0].cand;
	drill_answer_letter(&d, (uint8_t)((drill_letter(d.notes[0].midi) + 3) % 7));
	CHECK(d.weight[i] == 7);

	/* Flow: never more notes than slots, never two closer than the gap */
	drill_start(&d, 5, DRILL_FLOW, 3);
	for (n = 0; n < 3000; n++)
	{
		uint8_t a, b;

		drill_tick(&d);
		for (a = 0; a < DRILL_SLOTS; a++)
			for (b = (uint8_t)(a + 1); b < DRILL_SLOTS; b++)
				if (d.notes[a].state == DRILL_COMING && d.notes[b].state == DRILL_COMING)
					CHECK(d.notes[a].x - d.notes[b].x >= DRILL_GAP * 8 - 16 || d.notes[b].x - d.notes[a].x >= DRILL_GAP * 8 - 16);
	}

	CHECK_DONE("drill");
}
