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
static int on, off, last_on;

static void begin(uint8_t mode, uint8_t hands)
{
	practice_start(&p, piece, N, 384, 96, 500000ul, mode, hands);
	on = off = last_on = 0;
}

static void run(int frames)
{
	uint8_t s;

	while (frames--)
	{
		practice_frame(&p, FRAME);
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

	CHECK_DONE("practice");
}
