/* practice.c: a small piece, heard and played. */
#include "check.h"
#include "../src/practice.h"

#define R PRACTICE_RIGHT
#define L PRACTICE_LEFT
#define FRAME 16667ul

static const struct piece_event piece[] = {      /* beats of 96 ticks */
	{ 0, 96, 60, R }, { 0, 192, 48, L }, { 96, 96, 62, R },
	{ 192, 96, 64, R }, { 192, 96, 67, R }, { 192, 192, 55, L }, { 288, 96, 64, R },
};
#define N 7
static struct practice p;
static uint8_t marks[N];
static int on, off, last_on, clicks, accents;

static void begin(uint8_t mode, uint8_t hands)
{
	practice_start(&p, piece, marks, N, 384, 192, 96, 500000ul, mode, hands);
	on = off = last_on = clicks = accents = 0;
}

static void run(int frames)
{
	uint8_t s;

	while (frames--)
	{
		practice_frame(&p, FRAME);
		s = practice_click(&p);
		clicks += s != 0;
		accents += s == 2;
		while ((s = practice_next_sound(&p)) != 0)
			if (s & 0x80)
				off++;
			else
			{
				on++;
				last_on = s;
			}
	}
}

int main(void)
{
	/* Listen: everything sounds and stops, in two seconds; nothing is judged */
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);
	run(1);
	CHECK(on == 2 && p.left == 0);
	CHECK(practice_key(&p, 60) == 2 && practice_letter(&p, 0) == 255 && p.wrong == 0);
	run(115);
	CHECK(!p.done);
	run(6);
	CHECK(p.done && on == N && off == N && p.clock.tick == 384);

	/* Wait: stands at the first note for ever */
	begin(PRACTICE_WAIT, R);
	run(500);
	CHECK(p.clock.tick == 0 && on == 0 && p.n_want == 1 && p.want_pitch[0] == 60);
	CHECK(practice_key(&p, 61) == 0 && p.wrong == 1 && p.clock.tick == 0);    /* a wrong note does not move it */
	run(10);
	CHECK(p.clock.tick == 0);
	CHECK(practice_key(&p, 60) == 1);
	run(1);
	CHECK(on == 1 && last_on == 48);                  /* the coach's left hand comes with it */
	run(500);
	CHECK(p.clock.tick == 96 && p.want_pitch[0] == 62);
	CHECK(practice_letter(&p, 1) == 62);
	run(500);                                         /* a chord: both notes, in either order, each once */
	CHECK(p.clock.tick == 192 && p.n_want == 2 && p.left == 2);
	CHECK(practice_key(&p, 67) == 1 && p.left == 1);
	run(50);
	CHECK(p.clock.tick == 192);
	CHECK(practice_key(&p, 67) == 0);
	CHECK(practice_key(&p, 64) == 1);
	CHECK(practice_key(&p, 64) == 1 && p.left == 0);  /* played early, while the music is on its way there: it counts */
	run(500);
	CHECK(p.done && p.right == 5 && p.wrong == 2 && practice_accuracy(&p) == 71);
	CHECK(on == 2 && off == 2);                       /* the coach played the left hand only, and let go */

	/* both hands: the coach is silent and every note is asked for */
	begin(PRACTICE_WAIT, PRACTICE_BOTH);
	CHECK(p.n_want == 2 && practice_key(&p, 48) == 1 && practice_key(&p, 60) == 1 && practice_key(&p, 62) == 1);
	CHECK(p.n_want == 3 && practice_key(&p, 55) == 1 && practice_key(&p, 64) == 1 && practice_key(&p, 67) == 1);
	CHECK(practice_key(&p, 64) == 1);
	run(200);
	CHECK(p.done && on == 0 && p.right == N && practice_accuracy(&p) == 100);

	/* left hand alone, any octave */
	begin(PRACTICE_WAIT, L);
	CHECK(practice_key(&p, 60) == 0);
	p.any_octave = 1;
	CHECK(practice_key(&p, 60) == 1 && p.want_pitch[0] == 55 && p.want_tick == 192);
	run(500);
	CHECK(p.clock.tick == 192 && on == 2);            /* the right hand of the first two beats */

	/* half speed takes twice as long */
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);
	clock_set_scale(&p.clock, 50);
	run(120);
	CHECK(!p.done && p.clock.tick > 185 && p.clock.tick < 199);
	practice_silence(&p);
	CHECK(practice_next_sound(&p) & 0x80);

	/* the metronome: a bar (of two beats here) counted in, then every beat of the piece */
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);
	run(200);
	CHECK(clicks == 0);
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);
	p.metronome = 1;
	practice_range(&p, 0, 384, 0);
	run(1);
	CHECK(clicks == 1 && accents == 1 && p.beat == 1);
	run(57);
	CHECK(on == 0 && p.clock.tick == 0 && clicks == 2 && p.beat == 2);
	run(5);
	CHECK(on == 2 && clicks == 3 && accents == 2);
	run(200);
	CHECK(p.done && on == N && clicks == 6 && accents == 3);

	/* Listen, the second bar over and over: its notes only, all let go each time */
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);
	practice_range(&p, 192, 384, 1);
	run(59);
	CHECK(on == 4 && p.passes == 0);
	run(3);
	CHECK(p.passes == 1 && on == 7 && off == 4 && !p.done);
	practice_range(&p, 0, 192, 1);                    /* and the first: nothing of the second is heard */
	on = off = 0;
	run(59);
	CHECK(on == 3 && last_on == 62);
	run(3);
	CHECK(p.passes == 1 && last_on != 64 && last_on != 67 && last_on != 55);
	begin(PRACTICE_LISTEN, PRACTICE_BOTH);            /* with the metronome: counted in each time */
	p.metronome = 1;
	practice_range(&p, 192, 384, 1);
	run(119);
	CHECK(p.passes == 0 && clicks == 4 && accents == 2);
	run(4);
	CHECK(p.passes == 1 && p.count > 0 && clicks == 5 && accents == 3 && p.clock.tick == 192);

	/* Wait, a range: only its notes are asked for; each time is judged by itself */
	begin(PRACTICE_WAIT, R);
	practice_range(&p, 0, 192, 1);
	CHECK(practice_key(&p, 61) == 0 && practice_key(&p, 60) == 1 && practice_key(&p, 62) == 1);
	CHECK(p.left == 0 && practice_key(&p, 60) == 2);  /* much too early for the next time */
	run(70);
	CHECK(p.passes == 1 && p.last == 66 && p.right == 0 && p.wrong == 0 && p.want_pitch[0] == 60 && p.clock.tick == 0);
	practice_key(&p, 60);
	practice_key(&p, 62);
	run(50);
	CHECK(p.clock.tick > 144 && p.passes == 1);
	CHECK(practice_key(&p, 60) == 1 && p.passes == 2 && p.last == 100 && p.right == 1);   /* a little early: it counts */

	/* the loop taken off: on to the end, asking for what follows */
	begin(PRACTICE_WAIT, R);
	practice_range(&p, 0, 192, 1);
	practice_key(&p, 60);
	practice_key(&p, 62);
	practice_unloop(&p);
	CHECK(p.left == 2 && p.want_tick == 192 && !p.loop);

	/* playing ends the count-in */
	begin(PRACTICE_WAIT, R);
	p.metronome = 1;
	practice_range(&p, 0, 384, 0);
	run(20);
	CHECK(p.count > 0 && practice_key(&p, 60) == 1 && p.count == 0);
	run(3);
	CHECK(p.clock.tick > 0 && clicks == 2);

	/* a bar at a time */
	begin(PRACTICE_WAIT, L);
	practice_step(&p, 1);
	CHECK(p.clock.tick == 192 && p.want_pitch[0] == 55);
	practice_step(&p, 1);
	CHECK(p.clock.tick == 192);                       /* there is no third */
	practice_step(&p, 0);
	CHECK(p.clock.tick == 0 && p.want_pitch[0] == 48);
	practice_step(&p, 0);
	CHECK(p.clock.tick == 0);
	practice_key(&p, 48);
	run(500);
	practice_key(&p, 55);
	run(500);
	CHECK(p.done);
	practice_step(&p, 0);                             /* back into it from the end */
	CHECK(!p.done && p.clock.tick == 192 && p.left == 1);
	begin(PRACTICE_LISTEN, L);
	run(110);
	practice_step(&p, 0);
	CHECK(p.clock.tick == 192);                       /* well into a bar: its start first */
	practice_step(&p, 0);
	CHECK(p.clock.tick == 0);
	practice_range(&p, 192, 384, 1);
	practice_step(&p, 0);
	CHECK(p.clock.tick == 192);                       /* not out of the bars being repeated */
	{
		static const struct piece_event late[] = { { 0, 96, 60, R }, { 384 + 288, 96, 62, R } };

		practice_start(&p, late, marks, 2, 768, 384, 96, 500000ul, PRACTICE_WAIT, R);
		practice_step(&p, 1);
		run(300);
		CHECK(p.clock.tick == 384 + 288);         /* standing at a late first note ... */
		practice_step(&p, 0);
		CHECK(p.clock.tick == 0);                 /* ... is not stuck there */
	}

	/* Tempo: counted in; 60 ms is 11 ticks here and 150 ms is 28 */
	begin(PRACTICE_TEMPO, R);
	CHECK(p.near_on == 11 && p.near_all == 28 && p.count == 192 && p.want_pitch[0] == 60);
	run(28);
	CHECK(clicks == 1 && practice_key(&p, 60) == 2 && p.wrong == 0);          /* half a second early: not yet */
	run(31);
	CHECK(p.count > 0 && practice_key(&p, 60) == 1 && p.verdict == PRACTICE_ON_TIME && p.want_pitch[0] == 62);
	run(5);
	CHECK(on == 1 && last_on == 48 && clicks == 2);   /* the coach's hand; no metronome was asked for */
	run(18);
	CHECK(practice_key(&p, 62) == 1 && p.verdict == PRACTICE_EARLY);
	CHECK(practice_key(&p, 62) == 0 && p.tally[PRACTICE_EXTRA] == 1);
	run(46);
	CHECK(p.clock.tick > 192 + 11 && p.clock.tick < 192 + 28);
	CHECK(practice_letter(&p, 4) == 67 && p.verdict == PRACTICE_LATE && p.left == 1);
	run(8);
	CHECK(p.verdict == PRACTICE_MISSED && p.wrong == 2 && p.want_tick == 288);        /* the 64 of that chord */
	run(100);
	CHECK(p.done && p.right == 3 && p.wrong == 3 && p.tally[PRACTICE_MISSED] == 2 && practice_key(&p, 60) == 2);
	CHECK(practice_accuracy(&p) == 33 && practice_stars(&p) == 0 && !p.skipped);
	{
		uint8_t bars[PRACTICE_WORST];

		CHECK(practice_worst(&p, bars) == 2 && bars[0] == 2 && bars[1] == 1 && p.trouble[0] == 3 && p.trouble[1] == 5);
	}

	/* played perfectly; going back takes the marks back */
	{
		uint16_t i;
		int again;

		begin(PRACTICE_TEMPO, PRACTICE_BOTH);
		for (again = 0; again < 2; again++)
		{
			for (; !p.done; run(1))
				for (i = p.due; i < N; i++)
					if (!p.count && !marks[i] && piece[i].tick <= p.clock.tick)
						practice_key(&p, piece[i].pitch);
			CHECK(p.right == N && p.wrong == 0 && practice_accuracy(&p) == 100 && practice_stars(&p) == 3 && on == 0);
			if (!again)
			{
				practice_step(&p, 0);
				CHECK(!p.done && p.clock.tick == 192 && p.right == 3 && p.count == 192 && p.skipped);
			}
		}
		practice_speed(&p, 50);
		practice_speed(&p, 100);
		CHECK(practice_stars(&p) == 2 && p.near_all == 28);
	}

	/* repeated without a gap: the first note of the next time round may come early */
	begin(PRACTICE_TEMPO, R);
	practice_range(&p, 0, 192, 1);
	CHECK(p.skipped && p.count == 192);
	run(60);
	practice_key(&p, 60);
	run(30);
	practice_key(&p, 62);
	run(27);
	CHECK(p.passes == 0 && practice_key(&p, 60) == 1 && p.right == 2 && p.wrong == 0);
	run(8);
	CHECK(p.passes == 1 && p.last == 100 && p.right == 1 && p.wrong == 0 && p.want_pitch[0] == 62 && p.count == 0);
	run(60);
	CHECK(p.passes == 2 && p.last == 50 && p.right == 0 && p.wrong == 0);

	/* a pause starts the bar again */
	practice_resume(&p);
	CHECK(p.clock.tick == 0 && p.count == 192);

	/* the fourth note's bar in Wait */
	begin(PRACTICE_WAIT, R);
	practice_key(&p, 60);
	practice_key(&p, 62);
	practice_key(&p, 1);
	{
		uint8_t bars[PRACTICE_WORST];

		CHECK(practice_worst(&p, bars) == 1 && bars[0] == 2);
	}

	/* a beat that is not a quarter; a black key by its flat name */
	{
		static const struct piece_event three[] = { { 0, 48, 70, R }, { 144, 48, 61, R } };

		practice_start(&p, three, marks, 2, 288, 144, 96, 500000ul, PRACTICE_WAIT, R);
		p.beat_ticks = 48;
		p.metronome = p.flats = 1;
		practice_range(&p, 0, 288, 0);
		clicks = accents = 0;
		run(44);
		CHECK(clicks == 3 && accents == 1);
		CHECK(practice_letter(&p, 5) == 0 && practice_letter(&p, 6) == 70);
		CHECK(practice_name(61, 0) == 0 && practice_name(61, 1) == 1);
	}

	CHECK_DONE("practice");
}
