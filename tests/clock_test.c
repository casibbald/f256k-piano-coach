/* clock.c: real time to song ticks. */
#include "check.h"
#include "../src/clock.h"

static uint32_t run(struct song_clock *c, uint32_t step_us, uint32_t total_us)
{
	uint32_t ticks = 0, t;

	for (t = 0; t < total_us; t += step_us)
		ticks += clock_advance(c, step_us);
	return ticks;
}

int main(void)
{
	struct song_clock c;

	clock_init(&c, 96, 500000);                       /* 120 beats a minute */
	CHECK(run(&c, 1000, 500000) == 96);               /* one beat in thousandths of a second */
	CHECK(c.tick == 96);
	CHECK(run(&c, 16667, 60 * 16667) == 192);         /* a second of 60 Hz frames, give or take the frame length */
	CHECK(run(&c, 333, 999 * 1000) / 96 == 1);        /* nothing lost in the remainders: 333 us steps */

	clock_init(&c, 96, 500000);
	clock_set_scale(&c, 50);                          /* half speed */
	CHECK(run(&c, 1000, 1000000) == 96);
	clock_set_scale(&c, 75);
	CHECK(run(&c, 1000, 1000000) == 144);
	clock_set_scale(&c, 200);
	CHECK(run(&c, 1000, 1000000) == 384);

	clock_init(&c, 96, 1000000);                      /* 60 beats a minute, then a tempo change */
	CHECK(run(&c, 1000, 1000000) == 96);
	clock_set_tempo(&c, 250000);
	CHECK(run(&c, 1000, 1000000) == 384);

	clock_init(&c, 96, 500000);
	CHECK(clock_advance(&c, 3000000) == 576);         /* a long stretch in one call */
	clock_seek(&c, 1000);
	CHECK(c.tick == 1000 && clock_advance(&c, 500000) == 96 && c.tick == 1096);

	clock_init(&c, 96, 0);                            /* nonsense in: a usable clock out */
	CHECK(c.tempo_us == 500000);
	clock_set_tempo(&c, 0xfffffffful);
	CHECK(c.tempo_us == CLOCK_MAX_TEMPO_US && clock_advance(&c, 16000000ul) == 96);
	clock_set_scale(&c, 0);
	CHECK(c.scale == 1);

	CHECK_DONE("clock");
}
