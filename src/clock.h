/* The song clock: real time in, song ticks out.  It is the only thing that keeps musical
 * time; slowing down, stopping for Wait mode and looping are all done by how it is fed
 * and set.  Portable. */
#ifndef PC_CLOCK_H
#define PC_CLOCK_H

#include <stdint.h>

#define CLOCK_MAX_STEP_US  250000ul     /* longest stretch one clock_advance() call is asked to cover at once */
#define CLOCK_MAX_TEMPO_US 16000000ul   /* slowest tempo: microseconds a quarter note */

struct song_clock
{
	uint32_t tick;              /* song position */
	uint32_t rem;               /* what the last division left over, so no time is lost */
	uint32_t tempo_us;          /* microseconds a quarter note, as written in the piece */
	uint16_t ppq;               /* ticks a quarter note */
	uint8_t  scale;             /* percent of the written tempo, 1..200 */
};

void     clock_init(struct song_clock *c, uint16_t ppq, uint32_t tempo_us);
void     clock_set_tempo(struct song_clock *c, uint32_t tempo_us);
void     clock_set_scale(struct song_clock *c, uint8_t percent);
void     clock_seek(struct song_clock *c, uint32_t tick);
uint32_t clock_advance(struct song_clock *c, uint32_t elapsed_us);   /* ticks gone by */

#endif
