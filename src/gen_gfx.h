/* Written by tools/make_gfx.py (make gfx) from the Bravura font - do not edit. */
#ifndef PC_GEN_GFX_H
#define PC_GEN_GFX_H

#define GFX_UNIT 10        /* pixels between two staff lines */
#define GFX_SHADES 15      /* colours 1..15 run from nearly paper to ink */
#define GFX_STAFF 16       /* the staff lines' colour */
#define GFX_PAPER 18       /* the paper's */
#define GFX_TREBLE_TOP 16  /* row of the clef's picture that goes on the top line */
#define GFX_BASS_TOP 1

#define GFX_FAR 0x070000ul   /* src/gen_gfx.bin is loaded here, with the program */
#define GFX_WHOLE 0x070000ul
#define GFX_WHOLE_W 24
#define GFX_WHOLE_H 24
#define GFX_HALF 0x070240ul
#define GFX_HALF_W 24
#define GFX_HALF_H 24
#define GFX_BLACK 0x070480ul
#define GFX_BLACK_W 24
#define GFX_BLACK_H 24
#define GFX_STEM_UP 0x0706c0ul
#define GFX_STEM_UP_W 32
#define GFX_STEM_UP_H 32
#define GFX_STEM_DOWN 0x070ac0ul
#define GFX_STEM_DOWN_W 32
#define GFX_STEM_DOWN_H 32
#define GFX_FLAG_UP 0x070ec0ul
#define GFX_FLAG_UP_W 32
#define GFX_FLAG_UP_H 32
#define GFX_FLAG_DOWN 0x0712c0ul
#define GFX_FLAG_DOWN_W 32
#define GFX_FLAG_DOWN_H 32
#define GFX_LEDGER 0x0716c0ul
#define GFX_LEDGER_W 24
#define GFX_LEDGER_H 24
#define GFX_TREBLE 0x071900ul
#define GFX_TREBLE_W 29
#define GFX_TREBLE_H 74
#define GFX_BASS 0x072162ul
#define GFX_BASS_W 30
#define GFX_BASS_H 43
#define GFX_STAR 0x07266cul
#define GFX_STAR_W 24
#define GFX_STAR_H 24
#define GFX_STAR_OFF 0x0728acul
#define GFX_STAR_OFF_W 24
#define GFX_STAR_OFF_H 24
#define GFX_MARKS 0x072aecul
#define GFX_MARKS_W 8
#define GFX_MARKS_H 32

/* letters: 5 x 63 */
#define GFX_LETTERS_W 5
#define GFX_LETTERS_H 63
static const uint8_t gfx_letters[] = {
	0,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,0,
	1,0,0,0,0,
	1,0,0,0,0,
	1,0,0,0,1,
	0,1,1,1,0,
	1,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,1,
	1,0,0,0,1,
	1,0,0,0,1,
	1,0,0,0,1,
	1,1,1,1,0,
	1,1,1,1,1,
	1,0,0,0,0,
	1,0,0,0,0,
	1,1,1,1,0,
	1,0,0,0,0,
	1,0,0,0,0,
	1,1,1,1,1,
	1,1,1,1,1,
	1,0,0,0,0,
	1,0,0,0,0,
	1,1,1,1,0,
	1,0,0,0,0,
	1,0,0,0,0,
	1,0,0,0,0,
	0,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,0,
	1,0,1,1,1,
	1,0,0,0,1,
	1,0,0,0,1,
	0,1,1,1,0,
	0,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,1,
	1,1,1,1,1,
	1,0,0,0,1,
	1,0,0,0,1,
	1,0,0,0,1,
	1,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,1,
	1,1,1,1,0,
	1,0,0,0,1,
	1,0,0,0,1,
	1,1,1,1,0,
	0,1,0,1,0,
	0,1,0,1,0,
	1,1,1,1,1,
	0,1,0,1,0,
	1,1,1,1,1,
	0,1,0,1,0,
	0,1,0,1,0,
	1,0,0,0,0,
	1,0,0,0,0,
	1,0,1,1,0,
	1,1,0,0,1,
	1,0,0,0,1,
	1,1,0,0,1,
	1,0,1,1,0,
};

#endif
