/* Playing a piece: where the music is, which notes it is waiting for, what counts as
 * right.  In Listen the piece plays itself.  In Wait the music runs up to the next note
 * of the hand being practised and stands still until that is played; the other hand is
 * played by the coach.  In Tempo the music does not wait: every note is early, on time,
 * late or missed.  Portable: the caller shows practice.clock.tick and the notes
 * asked for, and sounds what practice_next_sound() and practice_click() hand it.
 * A range of bars can be repeated; with the metronome on, a bar is counted in first. */
#ifndef PC_PRACTICE_H
#define PC_PRACTICE_H

#include <stdint.h>

#include "clock.h"

#define PRACTICE_LISTEN  0
#define PRACTICE_WAIT    1
#define PRACTICE_TEMPO   2
#define PRACTICE_RIGHT   1
#define PRACTICE_LEFT    2
#define PRACTICE_BOTH    3

#define PRACTICE_CHORD   12     /* most notes asked for at once */
#define PRACTICE_VOICES  12     /* most notes the coach holds at once */
#define PRACTICE_SOUNDS  32     /* a power of two */
#define PRACTICE_BARS    144    /* bars whose mistakes are counted; the longest strip of notation has fewer in 4/4 */
#define PRACTICE_WORST   3

/* What became of a note in Tempo.  Real time, so a slower speed makes it easier. */
#define PRACTICE_EXTRA   0      /* a key that belonged to no note */
#define PRACTICE_ON_TIME 1
#define PRACTICE_EARLY   2
#define PRACTICE_LATE    3
#define PRACTICE_MISSED  4
#define PRACTICE_ON_US   60000ul        /* this close is on time ... */
#define PRACTICE_NEAR_US 150000ul       /* ... and this close is early or late */

struct piece_event              /* as in a .pcs file (tools/convert.py); sorted by tick */
{
	uint16_t tick, length;
	uint8_t  pitch;
	uint8_t  hand;              /* PRACTICE_RIGHT or PRACTICE_LEFT */
};

struct practice
{
	const struct piece_event *events;
	uint8_t *marks;             /* Tempo: one for each event; the high half is for the next time round */
	uint16_t n_events, end, bar;        /* bar: ticks a bar; pieces and ranges start on one */
	uint16_t from, to;          /* what is being played: the whole piece, or the bars being repeated */
	uint8_t  mode, hands, any_octave, done, loop, metronome;
	uint8_t  flats;             /* black keys are written as flats: which letter answers for them */
	uint16_t beat_ticks;        /* a beat of the metronome: a quarter, unless the caller sets it after practice_start() */
	uint8_t  slowest;           /* the slowest speed used, in percent: what the score is worth */
	uint8_t  skipped;           /* not the whole piece, or not straight through */
	struct song_clock clock;
	uint16_t next;              /* the first event the coach has not dealt with */
	uint16_t scan;              /* events from here on are after the notes asked for */
	uint16_t want_tick;         /* when the notes asked for are due */
	uint8_t  n_want, left;      /* the notes asked for (Tempo: the next ones), and how many are still to be played */
	uint8_t  want_pitch[PRACTICE_CHORD], want_hand[PRACTICE_CHORD], want_done[PRACTICE_CHORD];
	uint8_t  voice_pitch[PRACTICE_VOICES];      /* 0 = free */
	uint8_t  voice_hand[PRACTICE_VOICES];
	uint16_t voice_off[PRACTICE_VOICES];
	uint8_t  sounds[PRACTICE_SOUNDS], sound_in, sound_out;
	uint16_t right, wrong;              /* of this pass, when bars are being repeated */
	uint16_t tally[5];          /* Tempo: how many of each PRACTICE_EXTRA ... PRACTICE_MISSED */
	uint8_t  verdict, verdicts; /* the last of them, and how many there have been (it wraps) */
	uint16_t due;               /* Tempo: the first event that is still to be played or missed */
	uint16_t near_on, near_all; /* the two times above, in ticks at this speed */
	uint8_t  trouble[PRACTICE_BARS];        /* mistakes in each bar: 2 for a wrong or missed note, 1 for a badly timed one */
	uint16_t count;             /* ticks of the count-in still to come; the music stands still meanwhile */
	uint32_t beat_next;         /* the next beat, counted from a bar before the piece */
	uint8_t  click, beat;       /* a beat to be sounded (1, or 2 for a bar's first); which beat of the bar it was */
	uint16_t sought;            /* where practice_seek() last went */
	uint8_t  moved;             /* something has been played since */
	uint8_t  passes, last;      /* times the bars have been repeated (stops at 255), and how well the last time went */
};

void    practice_start(struct practice *p, const struct piece_event *events, uint8_t *marks, uint16_t n_events, uint16_t end, uint16_t bar,
                       uint16_t ppq, uint32_t tempo_us, uint8_t mode, uint8_t hands);
void    practice_range(struct practice *p, uint16_t from, uint16_t to, uint8_t loop);   /* and go to its start */
void    practice_speed(struct practice *p, uint8_t percent);
void    practice_resume(struct practice *p);                    /* after a pause: Tempo counts in, from the start of the bar */
void    practice_unloop(struct practice *p);                    /* go on from here, to the end of the piece */
void    practice_seek(struct practice *p, uint16_t tick, uint8_t count_in);
void    practice_step(struct practice *p, uint8_t forward);     /* a bar on, or back */
void    practice_frame(struct practice *p, uint32_t elapsed_us);
uint8_t practice_key(struct practice *p, uint8_t midi);         /* 1: asked for, 0: not, 2: nothing was being asked for */
uint8_t practice_letter(struct practice *p, uint8_t letter);    /* the pitch it was taken for, 0: not asked for, 255: nothing was */
uint8_t practice_next_sound(struct practice *p);                /* 0: no more; else a pitch, with bit 7 to stop it */
uint8_t practice_click(struct practice *p);                     /* a beat to sound now: 0 none, 1, 2 for a bar's first */
void    practice_silence(struct practice *p);                   /* stop everything the coach holds */
uint8_t practice_name(uint8_t pitch, uint8_t flats);            /* the letter a pitch is written with, 0 = C */
uint8_t practice_accuracy(const struct practice *p);            /* percent; in Tempo a badly timed note is half right */
uint8_t practice_stars(const struct practice *p);               /* 0 to 3 */
uint8_t practice_worst(const struct practice *p, uint8_t bars[PRACTICE_WORST]);     /* how many; bars from 1, the worst first */

#endif
