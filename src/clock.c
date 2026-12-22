#include "clock.h"

void clock_init(struct song_clock *c, uint16_t ppq, uint32_t tempo_us)
{
	c->tick = c->rem = 0;
	c->ppq = ppq ? ppq : 1;
	c->scale = 100;
	c->tempo_us = 500000ul;
	clock_set_tempo(c, tempo_us);
}

void clock_set_tempo(struct song_clock *c, uint32_t tempo_us)
{
	if (!tempo_us)
		return;
	c->tempo_us = tempo_us > CLOCK_MAX_TEMPO_US ? CLOCK_MAX_TEMPO_US : tempo_us;
	c->rem = 0;
}

void clock_set_scale(struct song_clock *c, uint8_t percent)
{
	c->scale = percent < 1 ? 1 : percent > 200 ? 200 : percent;
	c->rem = 0;
}

void clock_seek(struct song_clock *c, uint32_t tick)
{
	c->tick = tick;
	c->rem = 0;
}

/* ticks = microseconds * ppq * scale / (tempo * 100), with the remainder carried.  The
 * limits above keep both sides of the division inside 32 bits for a ppq up to 96:
 * 250000 * 96 * 200 is 4.8e9, so at a scale above 100 the step is halved. */
uint32_t clock_advance(struct song_clock *c, uint32_t elapsed_us)
{
	uint32_t den = c->tempo_us * 100ul, limit = c->scale > 100 ? CLOCK_MAX_STEP_US / 4 : CLOCK_MAX_STEP_US / 2;
	uint32_t step, num, ticks, total = 0;

	while (elapsed_us)
	{
		step = elapsed_us > limit ? limit : elapsed_us;
		elapsed_us -= step;
		num = step * c->ppq * c->scale + c->rem;
		ticks = num / den;
		c->rem = num - ticks * den;
		total += ticks;
	}
	c->tick += total;
	return total;
}
