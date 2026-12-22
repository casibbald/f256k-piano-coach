/* The Note Trainer: a typing tutor for notes.  Notes come in from the right of a grand
 * staff; the player names each one (a letter) or plays it (a key) before it reaches the
 * line.  This is the whole of its behaviour - what comes next, how fast, what counts -
 * with no knowledge of the machine: the caller shows drill.notes[] and sounds what
 * drill_take_events() reports.  Portable. */
#ifndef PC_DRILL_H
#define PC_DRILL_H

#include <stdint.h>

#define DRILL_LEVELS    6
#define DRILL_SLOTS     4       /* notes on the screen at once */
#define DRILL_CANDS     40      /* most notes a level chooses from */
#define DRILL_SESSION   40      /* notes in one drill */
#define DRILL_PASS      90      /* percent right for the level to count as passed */

#define DRILL_TREBLE    0
#define DRILL_BASS      1

#define DRILL_CALM      0       /* one note, waiting at DRILL_REST_X for as long as it takes */
#define DRILL_FLOW      1       /* notes keep coming; the speed follows the player */

/* Where things are, in pixels across a 320-wide screen.  A note's x is its centre. */
#define DRILL_ENTER_X   328     /* just off the right edge */
#define DRILL_LINE_X    60      /* a note that gets here was missed */
#define DRILL_REST_X    176     /* where a Calm note stops and waits */
#define DRILL_GAP       88      /* between one Flow note and the next */

#define DRILL_EMPTY     0
#define DRILL_COMING    1       /* waiting for its answer */
#define DRILL_WRONG     2       /* just answered wrongly: marked for a moment, still waiting */
#define DRILL_RIGHT     3       /* answered: marked for a moment, then gone */
#define DRILL_MISSED    4       /* reached the line: held there for a moment, then gone */

#define DRILL_NO_HINT   0xff

#define DRILL_EV_RIGHT  0x01    /* drill.event_midi is the note to sound */
#define DRILL_EV_WRONG  0x02
#define DRILL_EV_MISSED 0x04    /* drill.event_midi is the note that was missed */
#define DRILL_EV_DONE   0x08    /* the last note has gone */

#define DRILL_WHOLE     0
#define DRILL_HALF      1
#define DRILL_QUARTER   2
#define DRILL_EIGHTH    3

struct drill_level
{
	const char *name;
	uint8_t     lo[2], hi[2];   /* MIDI range drawn from on each staff, white keys only; lo > hi: staff not used */
};

struct drill_note
{
	uint8_t  state;             /* DRILL_* */
	uint8_t  midi;
	uint8_t  clef;              /* which staff it is written on */
	uint8_t  cand;              /* its place in drill.cand_* */
	uint8_t  value;             /* DRILL_WHOLE..DRILL_EIGHTH: how it is drawn; the answer does not depend on it */
	uint8_t  timer;             /* frames left of a mark */
	int16_t  x;                 /* eighths of a pixel */
	uint16_t age;               /* frames since it appeared */
};

struct drill
{
	struct drill_note notes[DRILL_SLOTS];
	uint8_t  level, pace;
	uint8_t  any_octave;        /* a played key counts if its name is right, whatever the octave */
	uint8_t  cand_midi[DRILL_CANDS], cand_clef[DRILL_CANDS];
	uint8_t  weight[DRILL_CANDS];   /* how often each is drawn: up after a mistake, down after a quick right answer */
	uint8_t  n_cand, last, last_value;
	uint8_t  speed;             /* Flow: eighths of a pixel a frame */
	uint8_t  streak;            /* right answers in a row */
	uint8_t  resolved;          /* notes finished with, right or missed */
	uint8_t  done;
	uint8_t  hinted;            /* drill_hint() gave an answer away: this drill cannot pass the level */
	uint8_t  events, event_midi;
	uint16_t rng;
	uint16_t right, wrong, missed;
	uint32_t frames;
	uint8_t  rt_hist[16];       /* right answers by how long they took, quarter seconds */
};

extern const struct drill_level drill_levels[DRILL_LEVELS];

void    drill_start(struct drill *d, uint8_t level, uint8_t pace, uint16_t seed);   /* level 0..DRILL_LEVELS-1 */
void    drill_tick(struct drill *d);                        /* once a display frame, 60 a second */
void    drill_answer_letter(struct drill *d, uint8_t letter);   /* 0 = C, 1 = D ... 6 = B */
void    drill_answer_key(struct drill *d, uint8_t midi);
uint8_t drill_hint(struct drill *d);                        /* letter of the note waiting for an answer, DRILL_NO_HINT if none */
uint8_t drill_take_events(struct drill *d);                 /* DRILL_EV_* since the last call */

uint8_t  drill_accuracy(const struct drill *d);             /* percent of answers and misses that were right */
uint16_t drill_per_minute(const struct drill *d);           /* right answers a minute */
uint16_t drill_median_ms(const struct drill *d);            /* typical time to a right answer */
uint8_t  drill_passed(const struct drill *d);

/* Where a note is written. */
uint8_t drill_letter(uint8_t midi);                         /* 0 = C ... 6 = B; a black key gives the white key below */
int8_t  drill_staff_step(uint8_t midi, uint8_t clef);       /* 0 = on the bottom line, 1 = the space above, ... 8 = the top line */
uint8_t drill_ledgers(int8_t step, int8_t *first);          /* how many ledger lines; *first = the step of the one nearest the staff */

#endif
