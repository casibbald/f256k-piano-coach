/* Piano Coach on the Foenix F256K2: oscar64 (f256k-support branch) + f256lib-oscar64.
 * This file is the machine: display, keys, MIDI, sound, the SD card.  What the Note
 * Trainer does is in trainer.c, which knows nothing of any of it.  Built as a single
 * translation unit: the core is included at the end.
 *
 * Build with oscar64's default optimisation (the Xenon 2 port found -O2 and -Os
 * miscompiling text output and a frame timer in the Foenijs emulator).
 *
 * Memory: the program has $0280-$9FFF (MMU slots 0-4).  Slot 5, $A000-$BFFF, holds the
 * loaded piece's tables: f256lib maps RAM there when it starts, so nothing that is needed
 * before that (the stack) or that must start as zero may be put in it.  The picture of the staff is
 * bitmap 0 at $010000; the pictures (gen_gfx.bin) are a second part of the .pgz, loaded
 * at $070000.  Nothing uses the heap. */
#include "f256lib.h"

#pragma region(main, 0x0280, 0xa000, , , {code, data, bss, heap, stack})
#pragma section(tables, 0, , , bss)
#pragma region(tables, 0xa000, 0xc000, , , {tables})
#pragma heapsize(0)
#pragma stacksize(512)

#include "midi_parse.h"
#include "drill.h"
#include "practice.h"
#include "gen_gfx.h"

/* ---- the screen: 320 x 240 graphics under 80 x 30 text ---- */
#define VIDEO_MODE      0x2f    /* VKY_MSTR_CTRL_0: text over graphics; bitmap and sprites on */
#define BITMAP_ADDR     0x010000ul
#define SCREEN_W        320u

#define TREBLE_Y        92      /* row of the treble staff's bottom line (E4) */
#define BASS_Y          172     /* row of the bass staff's bottom line (G2) */
#define STEP_Y          (GFX_UNIT / 2)
#define STAFF_LEFT      8
#define STAFF_RIGHT     312
#define CLEF_X          12
#define LINE_MARK_X     (DRILL_LINE_X - 10)   /* the line a note must not reach, just left of where it stops */

/* graphics colours: CLUT 0 is the picture, 1-3 show a note sprite in one colour */
#define G_STAFF         GFX_STAFF         /* (1..GFX_SHADES are the shades of the ink) */
#define G_MARK          (GFX_STAFF + 1)
#define CLUT_INK        0
#define CLUT_RIGHT      1
#define CLUT_WRONG      2
#define CLUT_MISSED     3

/* text colours (foreground and background slots are separate tables) */
#define T_INK           1       /* on the paper: background 0 is see-through */
#define T_RIGHT         2
#define T_WRONG         3
#define T_MISSED        4
#define T_DIM           5
#define T_HINT_INK      14
#define T_BAR_INK       15
#define T_CLEAR         0       /* background: none */
#define T_BAR           1       /* background of the title bar */
#define T_PAPER         2       /* background that hides the staff */
#define T_HINT          3       /* background of a flashing letter */

#define ROW_TITLE       0
#define ROW_STATS       2
#define ROW_LABEL       25
#define ROW_HELP        26
#define COLS            80

/* sprites: one notehead, one stem and two ledger lines for each of the drill's notes */
#define SPR_NOTE(i)     (i)
#define SPR_LEDGER(i,k) (DRILL_SLOTS + (i) * 2 + (k))
#define SPR_STEM(i)     (DRILL_SLOTS * 3 + (i))

#define SCREEN_MENU     0
#define SCREEN_PLAY     1
#define SCREEN_RESULT   2
#define SCREEN_PIECE    3
#define SCREEN_LIST     4

#define SAVE_FILE       "coach.dat"
#define SAVE_MAGIC      0xc1

struct record
{
	byte accuracy;              /* percent, 0 = never finished */
	byte per_minute;
};

static struct drill       trainer;     /* (not "drill": oscar64 crashes on a variable named like its struct) */
static struct midi_parser midi;
static struct record      best[DRILL_LEVELS][2];
static byte screen, level, pace, paused, any_octave, echo = 1, hints = 1;
static byte hint_col, hint_lit, hint_frames;   /* where the help line's letters start; which is lit (0xff none) */
static byte has_midi;           /* a K2 or Jr2: MIDI ports and the SAM2695 are there */
static byte frame_now;
static uint16_t spins;          /* how often the main loop has run: what the drill's dice start from */
static byte key_down;           /* the key being held, so that its repeats are not taken as answers */
static byte tone_frames, thud_frames, sam_note, sam_frames;
static byte label_col[DRILL_SLOTS];
static uint16_t shown_right, shown_wrong, shown_missed;
static byte shown_resolved;

/* ---- drawing ---- */
static void dma_run(byte mode)
{
	POKE(DMA_CTRL, mode | DMA_CTRL_START);
	while (PEEK(DMA_STATUS) & DMA_STAT_BUSY)
		;
	POKE(DMA_CTRL, 0);
}

static void fill(uint16_t x, uint16_t y, uint16_t width, uint16_t height, byte colour)
{
	POKE(DMA_CTRL, DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
	POKE(DMA_FILL_VAL, colour);
	POKEA(DMA_DST_ADDR, BITMAP_ADDR + (uint32_t)y * SCREEN_W + x);
	POKEW(DMA_WIDTH, width);
	POKEW(DMA_HEIGHT, height);
	POKEW(DMA_STRIDE_DST, SCREEN_W);
	dma_run(DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
}

/* A picture: one from gen_gfx.h, or one in the program's own memory, which is RAM at the same addresses. */
static void stamp(uint32_t picture, uint16_t width, uint16_t height, uint16_t x, uint16_t y)
{
	POKE(DMA_CTRL, DMA_CTRL_2D | DMA_CTRL_ENABLE);
	POKEA(DMA_SRC_ADDR, picture);
	POKEA(DMA_DST_ADDR, BITMAP_ADDR + (uint32_t)y * SCREEN_W + x);
	POKEW(DMA_WIDTH, width);
	POKEW(DMA_HEIGHT, height);
	POKEW(DMA_STRIDE_SRC, width);
	POKEW(DMA_STRIDE_DST, SCREEN_W);
	dma_run(DMA_CTRL_2D | DMA_CTRL_ENABLE);
}

static void draw_staff(void)
{
	byte i;

	fill(0, 0, SCREEN_W, 240, 0);
	for (i = 0; i < 5; i++)
	{
		fill(STAFF_LEFT, TREBLE_Y - i * GFX_UNIT, STAFF_RIGHT - STAFF_LEFT, 1, G_STAFF);
		fill(STAFF_LEFT, BASS_Y - i * GFX_UNIT, STAFF_RIGHT - STAFF_LEFT, 1, G_STAFF);
	}
	/* the clefs' pictures have the staff lines behind them in them */
	stamp(GFX_TREBLE, GFX_TREBLE_W, GFX_TREBLE_H, CLEF_X, TREBLE_Y - 4 * GFX_UNIT - GFX_TREBLE_TOP);
	stamp(GFX_BASS, GFX_BASS_W, GFX_BASS_H, CLEF_X, BASS_Y - 4 * GFX_UNIT - GFX_BASS_TOP);
	fill(STAFF_LEFT, TREBLE_Y - 4 * GFX_UNIT, 1, BASS_Y - TREBLE_Y + 4 * GFX_UNIT + 1, G_STAFF);   /* the two staves joined at the left */
	fill(LINE_MARK_X, TREBLE_Y - 6 * GFX_UNIT, 2, BASS_Y - TREBLE_Y + 8 * GFX_UNIT, G_MARK);
}

/* Colours 1..GFX_SHADES of a CLUT: from nearly the paper's colour to the ink's, for smooth edges. */
static byte shade(byte paper, byte ink, byte k)
{
	return (byte)((paper * (uint16_t)(GFX_SHADES - k) + ink * (uint16_t)k) / GFX_SHADES);
}

static void ink_ramp(byte clut, byte red, byte green, byte blue)
{
	byte k;

	for (k = 1; k <= GFX_SHADES; k++)
		graphicsDefineColor(clut, k, shade(0xf2, red, k), shade(0xee, green, k), shade(0xe0, blue, k));
}

static void display_init(void)
{
	textReset();                              /* 80 x 30 */
	textDefineForegroundColor(T_INK, 0x18, 0x18, 0x30);
	textDefineForegroundColor(T_RIGHT, 0x10, 0x88, 0x30);
	textDefineForegroundColor(T_WRONG, 0xc8, 0x20, 0x20);
	textDefineForegroundColor(T_MISSED, 0xc0, 0x68, 0x00);
	textDefineForegroundColor(T_DIM, 0x78, 0x78, 0x80);
	textDefineForegroundColor(T_HINT_INK, 0xff, 0xff, 0xff);
	textDefineForegroundColor(T_BAR_INK, 0xff, 0xff, 0xff);
	textDefineBackgroundColor(T_BAR, 0x20, 0x30, 0x60);
	textDefineBackgroundColor(T_PAPER, 0xf2, 0xee, 0xe0);
	textDefineBackgroundColor(T_HINT, 0xe0, 0x78, 0x00);
	textEnableBackgroundColors(true);

	graphicsSetBackgroundRGB(0xf2, 0xee, 0xe0);
	graphicsSetBorderRGB(0xf2, 0xee, 0xe0);
	ink_ramp(CLUT_INK, 0x18, 0x18, 0x30);
	graphicsDefineColor(CLUT_INK, G_STAFF, 0x58, 0x58, 0x68);
	graphicsDefineColor(CLUT_INK, GFX_PAPER, 0xf2, 0xee, 0xe0);
	graphicsDefineColor(CLUT_INK, G_MARK, 0xe0, 0x90, 0x90);
	ink_ramp(CLUT_RIGHT, 0x10, 0xa0, 0x38);
	ink_ramp(CLUT_WRONG, 0xd8, 0x20, 0x20);
	ink_ramp(CLUT_MISSED, 0xe0, 0x78, 0x00);

	draw_staff();
	spriteReset();
	POKE(VKY_BM0_CTRL, 1 | (CLUT_INK << 1));
	POKEA(VKY_BM0_ADDR_L, BITMAP_ADDR);
	POKE(VKY_BM1_CTRL, 0);
	POKE(VKY_BM2_CTRL, 0);
	POKE(VKY_LAYER_CTRL_0, 0x10);             /* layers 0, 1, 2: bitmaps 0, 1, 2 - only bitmap 0 is on */
	POKE(VKY_LAYER_CTRL_1, 0x02);
	POKE(VKY_MSTR_CTRL_0, VIDEO_MODE);
}

/* ---- text ---- */
static void row_clear(byte row, byte back)
{
	textFillBox(0, row, COLS - 1, row, ' ', T_INK, back);   /* one row a call: textFillBox() goes wrong on more */
}

static void rows_clear(byte from, byte to, byte back)
{
	for (; from <= to; from++)
		row_clear(from, back);
}

static byte put(byte col, byte row, const char *s, byte fore, byte back)
{
	textDrawStringAt(col, row, s, fore, back);
	while (*s++)
		col++;
	return col;
}

static byte put_number(byte col, byte row, uint16_t value, byte fore, byte back)
{
	char digits[6];
	byte i = 5;

	digits[5] = 0;
	do
	{
		digits[--i] = (char)('0' + value % 10);
		value /= 10;
	}
	while (value);
	return put(col, row, digits + i, fore, back);
}

static void title(const char *right)
{
	row_clear(ROW_TITLE, T_BAR);
	put(1, ROW_TITLE, "PIANO COACH", T_BAR_INK, T_BAR);
	put(16, ROW_TITLE, "Note Trainer", T_BAR_INK, T_BAR);
	if (right)
		put(34, ROW_TITLE, right, T_BAR_INK, T_BAR);
}

/* ---- sound.  Notes: the SAM2695 where there is one, else a PSG voice (the emulators, an
 * F256K).  The knock for a wrong answer is always a PSG voice, so it can never get in
 * among the bytes of a MIDI message. ---- */
static void psg(byte value)
{
	POKE(VKY_PSG0, value);
	POKE(VKY_PSG1, value);
}

static void psg_tone(byte voice, uint16_t divider, byte quiet)   /* quiet 0 = loudest, 15 = off */
{
	psg((byte)(0x80 | (voice << 5) | (divider & 0x0f)));
	psg((byte)((divider >> 4) & 0x3f));
	psg((byte)(0x90 | (voice << 5) | quiet));
}

static void psg_off(byte voice)
{
	psg((byte)(0x9f | (voice << 5)));
}

static void sam(byte status, byte a, byte b)
{
	POKE(MIDI_FIFO, status);
	POKE(MIDI_FIFO, a);
	POKE(MIDI_FIFO, b);
}

/* The PSG's divider for a MIDI note: 3.58 MHz / 32 / frequency, at most 1023, so the
 * lowest notes are played an octave or two up. */
static uint16_t psg_divider(byte note)
{
	static const uint16_t octave[12] = { 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226 };   /* C4-B4 */
	uint16_t d = octave[note % 12];
	byte o = note / 12;

	while (o > 5)
	{
		d >>= 1;
		o--;
	}
	while (o < 5 && d < 512)
	{
		d <<= 1;
		o++;
	}
	return d;
}

static void note_sound(byte note)
{
	if (has_midi)
	{
		if (sam_frames)
			sam(0x80, sam_note, 0);
		sam(0x90, note, 96);
		sam_note = note;
		sam_frames = 40;
	}
	else
	{
		psg_tone(0, psg_divider(note), 2);
		tone_frames = 14;
	}
}

static void knock(uint16_t divider, byte frames)
{
	psg_tone(2, divider, 3);
	thud_frames = frames;
}

static void sound_frame(void)
{
	if (tone_frames && !--tone_frames)
		psg_off(0);
	if (thud_frames && !--thud_frames)
		psg_off(2);
	if (sam_frames && !--sam_frames)
		sam(0x80, sam_note, 0);
}

static void sound_init(void)
{
	POKE(VKY_SYS1, PEEK(VKY_SYS1) & (byte)~SYS_PSG_ST);   /* both PSGs in both ears */
	psg_off(0);
	psg_off(1);
	psg_off(2);
	psg(0xff);
	if (has_midi)
	{
		POKE(MIDI_FIFO, 0xc0);                /* channel 1: the piano */
		POKE(MIDI_FIFO, 0);
		POKE(MIDI_FIFO, 0xc1);                /* and 2, the coach's */
		POKE(MIDI_FIFO, 0);
	}
}

/* ---- the SD card ---- */
/* Where the files are: in the folder the program was started from.
 * The loader hands over the path it was given.  It is only believed when it looks like one: what comes from a
 * start over the USB cable, or from a loader that kept it where this program now is, does not.  Then the
 * folders it is usually in are tried. */
#define HOME_MAX        80
static char home[HOME_MAX + 32];          /* "" or "Applications/Something/", and room for a name after it */
static byte home_len;

static void home_set(const char *folder)
{
	for (home_len = 0; folder[home_len] && home_len < HOME_MAX - 1; home_len++)
		home[home_len] = folder[home_len];
	if (home_len)
		home[home_len++] = '/';
	home[home_len] = 0;
}

static const char *home_path(const char *name)
{
	byte i = 0;

	do
		home[home_len + i] = name[i];
	while (name[i++] && i < 31);
	home[home_len + 31] = 0;
	return home;
}

static byte home_told(int argc, char *argv[])
{
	static const char ending[] = ".pgz";
	const char *path;
	byte n = 0, folder = 0, i;
	char c;

	if (argc < 1 || argc > 15)
		return 0;
	path = argv[0];
	for (; path[n]; n++)
	{
		if (n == HOME_MAX - 2 || path[n] < 32 || path[n] > 126)
			return 0;
		home[n] = path[n];
		if (path[n] == '/')
			folder = n + 1;
	}
	if (n < 5)
		return 0;
	for (i = 0, n -= 4; i < 4; i++, n++)      /* (as one long condition, oscar64 looked at the wrong last letter) */
	{
		c = home[n];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c + 32);
		if (c != ending[i])
			return 0;
	}
	home_len = folder;
	home[folder] = 0;
	return 1;
}


static byte home_there(void)              /* is it a folder on this card? */
{
	char *dir;

	if (!home_len)
		return 0;
	home[home_len - 1] = 0;
	dir = fileOpenDir(home);
	home[home_len - 1] = '/';
	if (!dir)
		return 0;
	fileCloseDir(dir);
	return 1;
}

static const char *home_dir(void)        /* the folder's name alone */
{
	static char dir[HOME_MAX];
	byte i;

	for (i = 0; i + 1 < home_len; i++)
		dir[i] = home[i];
	dir[i] = 0;
	return dir;
}

static void folder_find(int argc, char *argv[])
{
	if (home_told(argc, argv))
		return;
	home_set("Applications/Piano Coach");
	if (home_there())
		return;
	home_set("coach");
	if (!home_there())
		home_set("");
}

/* Where a file is: its name and ending, after the folder. */
static const char *path_of(const char *name, const char *ending)
{
	byte n, i;

	home_path(name);
	for (n = home_len; home[n]; n++)
		;
	for (i = 0; ending[i] && n < sizeof(home) - 1; i++)
		home[n++] = ending[i];
	home[n] = 0;
	return home;
}

/* ---- the best result of every level and pace ---- */
static void best_load(void)
{
	byte buffer[1 + sizeof(best)];
	uint8_t *fd = fileOpen(path_of(SAVE_FILE, ""), "r");
	byte i;

	if (!fd)
		return;
	if (fileRead(buffer, 1, sizeof(buffer), fd) == (int16_t)sizeof(buffer) && buffer[0] == SAVE_MAGIC)
		for (i = 0; i < sizeof(best); i++)
			((byte *)best)[i] = buffer[1 + i];
	fileClose(fd);
}

/* Making a new file spoils the first characters on the screen (seen in the Foenijs
 * emulator, which runs the real kernel): draw the title again after a save. */
static void best_save(void)
{
	byte buffer[1 + sizeof(best)];
	uint8_t *fd = fileOpen(path_of(SAVE_FILE, ""), "w");
	byte i;

	if (!fd)
		return;
	buffer[0] = SAVE_MAGIC;
	for (i = 0; i < sizeof(best); i++)
		buffer[1 + i] = ((byte *)best)[i];
	fileWrite(buffer, 1, sizeof(buffer), fd);
	fileClose(fd);
}

/* ---- the three screens ---- */
static void notes_hide(void)
{
	byte i;

	for (i = 0; i < DRILL_SLOTS * 4; i++)
		spriteSetVisible(i, false);
	for (i = 0; i < DRILL_SLOTS; i++)
		label_col[i] = 0xff;
}

static void menu_show(void)
{
	byte l, row, col;

	screen = SCREEN_MENU;
	notes_hide();
	title(0);
	rows_clear(1, 29, T_PAPER);
	put(4, 3, "Choose a level", T_INK, T_PAPER);
	for (l = 0; l < DRILL_LEVELS; l++)
	{
		row = (byte)(5 + l * 2);
		col = put_number(4, row, (uint16_t)(l + 1), T_INK, T_PAPER);
		put((byte)(col + 2), row, drill_levels[l].name, T_INK, T_PAPER);
		if (best[l][pace].accuracy)
		{
			col = put_number(36, row, best[l][pace].accuracy, T_DIM, T_PAPER);
			col = put(col, row, "% right, ", T_DIM, T_PAPER);
			col = put_number(col, row, best[l][pace].per_minute, T_DIM, T_PAPER);
			col = put(col, row, " a minute", T_DIM, T_PAPER);
			if (best[l][pace].accuracy >= DRILL_PASS)
				put((byte)(col + 2), row, "PASSED", T_RIGHT, T_PAPER);
		}
	}
	put(4, 18, "P  Pace:", T_INK, T_PAPER);
	put(14, 18, pace == DRILL_CALM ? "Calm - one note at a time, no clock" : "Flow - notes keep coming, faster as you get them right",
	    T_INK, T_PAPER);
	put(4, 20, "H  Hints:", T_INK, T_PAPER);
	put(14, 20, hints ? "on - the answer's letter flashes (turn off to pass a level)" : "off", T_INK, T_PAPER);
	if (has_midi)
	{
		put(4, 22, "O  Keys:", T_INK, T_PAPER);
		put(14, 22, any_octave ? "the right note in any octave counts" : "only the exact key counts", T_INK, T_PAPER);
		put(4, 24, "S  Sound:", T_INK, T_PAPER);
		put(14, 24, echo ? "the F256 plays what you play" : "the keyboard plays itself", T_INK, T_PAPER);
		put(4, 26, "MIDI keyboard: play each note, or press its letter", T_DIM, T_PAPER);
	}
	else
		put(4, 26, "No MIDI on this machine: answer with the letter keys", T_DIM, T_PAPER);
	put(4, 28, "Press 1 to 6 to start, M for music: pieces to play, or RUN STOP to leave", T_INK, T_PAPER);
}

static void stats_show(void)
{
	byte col;

	row_clear(ROW_STATS, T_CLEAR);
	col = put(2, ROW_STATS, "Right ", T_INK, T_CLEAR);
	col = put_number(col, ROW_STATS, trainer.right, T_RIGHT, T_CLEAR);
	col = put((byte)(col + 3), ROW_STATS, "Wrong ", T_INK, T_CLEAR);
	col = put_number(col, ROW_STATS, trainer.wrong, T_WRONG, T_CLEAR);
	if (pace == DRILL_FLOW)
	{
		col = put((byte)(col + 3), ROW_STATS, "Missed ", T_INK, T_CLEAR);
		col = put_number(col, ROW_STATS, trainer.missed, T_MISSED, T_CLEAR);
	}
	col = put(60, ROW_STATS, "Note ", T_INK, T_CLEAR);
	col = put_number(col, ROW_STATS, (uint16_t)(trainer.resolved < DRILL_SESSION ? trainer.resolved + 1 : DRILL_SESSION), T_INK, T_CLEAR);
	col = put(col, ROW_STATS, " of ", T_INK, T_CLEAR);
	put_number(col, ROW_STATS, DRILL_SESSION, T_INK, T_CLEAR);
	shown_right = trainer.right;
	shown_wrong = trainer.wrong;
	shown_missed = trainer.missed;
	shown_resolved = trainer.resolved;
}

static void play_show(void)
{
	byte col;

	screen = SCREEN_PLAY;
	paused = 0;
	notes_hide();
	title(0);
	col = put_number(34, ROW_TITLE, (uint16_t)(level + 1), T_BAR_INK, T_BAR);
	put((byte)(col + 2), ROW_TITLE, drill_levels[level].name, T_BAR_INK, T_BAR);
	put(74, ROW_TITLE, pace == DRILL_CALM ? "Calm" : "Flow", T_BAR_INK, T_BAR);
	rows_clear(1, 29, T_CLEAR);
	hint_col = put(2, ROW_HELP, has_midi ? "Play the note, or press its letter:  " : "Press the letter of the note:  ", T_INK, T_CLEAR);
	put(hint_col, ROW_HELP, "C D E F G A B", T_INK, T_CLEAR);
	hint_lit = 0xff;
	hint_frames = 0;
	put(2, ROW_HELP + 2, "SPACE pause    H hints on/off    Q menu", T_DIM, T_CLEAR);
	trainer.any_octave = any_octave;
	drill_start(&trainer, level, pace, (uint16_t)(spins ^ ((uint16_t)frame_now << 8)));
	stats_show();
}

static void result_show(void)
{
	struct record *b = &best[level][pace];
	byte accuracy = drill_accuracy(&trainer), col;
	uint16_t per_minute = drill_per_minute(&trainer), ms = drill_median_ms(&trainer);

	screen = SCREEN_RESULT;
	notes_hide();
	if (!trainer.hinted && (accuracy > b->accuracy || (accuracy == b->accuracy && per_minute > b->per_minute)))
	{
		b->accuracy = accuracy;
		b->per_minute = (byte)(per_minute > 255 ? 255 : per_minute);
		best_save();
		title(0);
	}
	rows_clear(1, 29, T_PAPER);
	col = put(4, 5, "Level ", T_INK, T_PAPER);
	col = put_number(col, 5, (uint16_t)(level + 1), T_INK, T_PAPER);
	put((byte)(col + 2), 5, drill_levels[level].name, T_INK, T_PAPER);
	col = put_number(4, 8, trainer.right, T_INK, T_PAPER);
	col = put(col, 8, " right, ", T_INK, T_PAPER);
	col = put_number(col, 8, trainer.wrong, T_INK, T_PAPER);
	col = put(col, 8, " wrong", T_INK, T_PAPER);
	if (pace == DRILL_FLOW)
	{
		col = put(col, 8, ", ", T_INK, T_PAPER);
		col = put_number(col, 8, trainer.missed, T_INK, T_PAPER);
		col = put(col, 8, " missed", T_INK, T_PAPER);
	}
	col = put((byte)(col + 3), 8, "= ", T_INK, T_PAPER);
	col = put_number(col, 8, accuracy, T_INK, T_PAPER);
	put(col, 8, "%", T_INK, T_PAPER);
	col = put_number(4, 10, per_minute, T_INK, T_PAPER);
	col = put(col, 10, " notes a minute", T_INK, T_PAPER);
	if (ms)
	{
		col = put(col, 10, ", typically ", T_INK, T_PAPER);
		col = put_number(col, 10, (uint16_t)(ms / 1000), T_INK, T_PAPER);
		col = put(col, 10, ".", T_INK, T_PAPER);
		col = put_number(col, 10, (uint16_t)(ms % 1000 / 100), T_INK, T_PAPER);
		put(col, 10, " seconds each", T_INK, T_PAPER);
	}
	if (drill_passed(&trainer))
		put(4, 13, level + 1 < DRILL_LEVELS ? "PASSED - press N for the next level" : "PASSED - that was the last level", T_RIGHT, T_PAPER);
	else if (trainer.hinted)
		put(4, 13, "Hints were on. Press H to turn them off, then RETURN to try for a pass", T_MISSED, T_PAPER);
	else
	{
		col = put(4, 13, "Not yet: ", T_MISSED, T_PAPER);
		col = put_number(col, 13, DRILL_PASS, T_MISSED, T_PAPER);
		put(col, 13, "% right passes a level", T_MISSED, T_PAPER);
	}
	put(4, 27, "RETURN again    N next level    Q menu", T_INK, T_PAPER);
}

/* ---- the drill on the screen ---- */
static const char letter_names[7] = { 'C', 'D', 'E', 'F', 'G', 'A', 'B' };

static void notes_show(void)
{
	const struct drill_note *n;
	byte i, k, clut, ledgers, col;
	int8_t step, first;
	uint16_t x, y, base;
	uint32_t picture = 0;

	for (i = 0; i < DRILL_SLOTS; i++)
	{
		n = &trainer.notes[i];
		col = 0xff;
		if (n->state == DRILL_EMPTY)
		{
			spriteSetVisible(SPR_NOTE(i), false);
			spriteSetVisible(SPR_STEM(i), false);
			ledgers = 0;
			x = y = base = 0;
			step = first = 0;
		}
		else
		{
			clut = n->state == DRILL_RIGHT ? CLUT_RIGHT : n->state == DRILL_WRONG ? CLUT_WRONG
			       : n->state == DRILL_MISSED ? CLUT_MISSED : CLUT_INK;
			step = drill_staff_step(n->midi, n->clef);
			base = n->clef == DRILL_TREBLE ? TREBLE_Y : BASS_Y;
			x = (uint16_t)(n->x >> 3);
			y = (uint16_t)(base - step * STEP_Y);
			picture = n->value == DRILL_WHOLE ? GFX_WHOLE
			          : n->value == DRILL_HALF ? GFX_HALF : GFX_BLACK;
			spriteDefine(SPR_NOTE(i), picture, 24, clut, 0);
			spriteSetPosition(SPR_NOTE(i), (uint16_t)(x - 12 + 32), (uint16_t)(y - 12 + 32));
			spriteSetVisible(SPR_NOTE(i), true);
			if (n->value == DRILL_WHOLE)
				spriteSetVisible(SPR_STEM(i), false);
			else
			{
				if (step < 4)                 /* below the middle line the stem goes up, on the right */
				{
					picture = n->value == DRILL_EIGHTH ? GFX_FLAG_UP : GFX_STEM_UP;
					spriteSetPosition(SPR_STEM(i), (uint16_t)(x + 3 + 32), (uint16_t)(y - 34 + 32));
				}
				else
				{
					picture = n->value == DRILL_EIGHTH ? GFX_FLAG_DOWN : GFX_STEM_DOWN;
					spriteSetPosition(SPR_STEM(i), (uint16_t)(x - 7 + 32), (uint16_t)(y + 3 + 32));
				}
				spriteDefine(SPR_STEM(i), picture, 32, clut, 0);
				spriteSetVisible(SPR_STEM(i), true);
			}
			ledgers = drill_ledgers(step, &first);
			if (n->state == DRILL_RIGHT || n->state == DRILL_MISSED)
				col = (byte)(x >> 2);
		}
		for (k = 0; k < 2; k++)
			if (k < ledgers)
			{
				y = (uint16_t)(base - (first < 0 ? first - 2 * k : first + 2 * k) * STEP_Y);
				spriteDefine(SPR_LEDGER(i, k), GFX_LEDGER, 24, CLUT_INK, 0);
				spriteSetPosition(SPR_LEDGER(i, k), (uint16_t)(x - 12 + 32), (uint16_t)(y - 12 + 32));
				spriteSetVisible(SPR_LEDGER(i, k), true);
			}
			else
				spriteSetVisible(SPR_LEDGER(i, k), false);
		if (col != label_col[i])                  /* the note's name, under a note that has just been settled */
		{
			if (label_col[i] != 0xff)
				textSetCharAt(label_col[i], ROW_LABEL, ' ');
			if (col != 0xff)
				textSetCharAndAttrAt(col, ROW_LABEL, letter_names[drill_letter(n->midi)],
				                     (byte)(((n->state == DRILL_RIGHT ? T_RIGHT : T_MISSED) << 4) | T_CLEAR));
			label_col[i] = col;
		}
	}
	if (trainer.right != shown_right || trainer.wrong != shown_wrong || trainer.missed != shown_missed
	    || trainer.resolved != shown_resolved)
		stats_show();
}

/* The hint: the letter of the note to be answered flashes in the help line. */
static void hint_letter(byte letter, byte lit)
{
	textSetCharAndAttrAt((byte)(hint_col + letter * 2), ROW_HELP, letter_names[letter],
	                     lit ? (byte)((T_HINT_INK << 4) | T_HINT) : (byte)((T_INK << 4) | T_CLEAR));
}

static void hint_show(void)
{
	byte want = 0xff;

	if (hints && !paused)
	{
		want = drill_hint(&trainer);
		if (++hint_frames & 0x10)                 /* about two flashes a second */
			want = 0xff;
	}
	if (want == hint_lit)
		return;
	if (hint_lit != 0xff)
		hint_letter(hint_lit, 0);
	if (want != 0xff)
		hint_letter(want, 1);
	hint_lit = want;
}

static void drill_events(void)
{
	byte e = drill_take_events(&trainer);

	if (e & DRILL_EV_RIGHT)
		note_sound(trainer.event_midi);
	if (e & DRILL_EV_WRONG)
		knock(900, 6);
	if (e & DRILL_EV_MISSED)
		knock(1020, 16);
	if (e & DRILL_EV_DONE)
		result_show();
}

#include "f256k_piece.c"

/* Start the K2 afresh, by the kernel's own way in: a cartridge first, then SuperBASIC.  Not f256Reset(): on
 * a K2 its reset does nothing, and it then puts memory where the kernel is and jumps to what lies there. */
static void restart(void)
{
	byte from = kernelGetTimerAbsolute(TIMER_FRAMES);

	do                                        /* the key must be up, or what starts next gets it too */
		kernelNextEvent();
	while (kernelEventData.type != kernelEvent(key.RELEASED) && (byte)(kernelGetTimerAbsolute(TIMER_FRAMES) - from) < 60);
	__asm volatile { sei }
	POKE_MEMMAP(MMU_IO_CTRL, MMU_IO_PAGE_0);
	POKE(VKY_MSTR_CTRL_1, 0);
	POKE(VKY_MSTR_CTRL_0, 1);                 /* letters only */
	POKE_MEMMAP(MMU_MEM_CTRL, 0xb3);
	POKE_MEMMAP(MMU_MEM_BANK_7, 0x7f);        /* the kernel's start, in flash */
	__asm volatile { jmp ($fffc) }
}

/* Out of the program: the K2 restarts, into whatever starts it (Forge on a cartridge, or SuperBASIC). */
static void leave(void)
{
	psg_off(0);
	psg_off(1);
	psg_off(2);
	if (has_midi)
	{
		sam(0xb0, 123, 0);                    /* all notes off, on both channels */
		sam(0xb1, 123, 0);
	}
	restart();
}

/* ---- keys ---- */
#define KEY_STOP        3                         /* RUN STOP: back, as Q, on every screen */
#define KEY_ESC         27                        /* the same, on a PS/2 keyboard */

static void key_pressed(char c)
{
	byte l;

	if (c == KEY_STOP || c == KEY_ESC)
		c = 'q';
	if (c >= 'A' && c <= 'Z')
		c = (char)(c + ('a' - 'A'));
	switch (screen)
	{
	case SCREEN_MENU:
		if (c >= '1' && c < '1' + DRILL_LEVELS)
		{
			level = (byte)(c - '1');
			play_show();
		}
		else if (c == 'm')
			list_show();
		else if (c == 'p')
		{
			pace = pace == DRILL_CALM ? DRILL_FLOW : DRILL_CALM;
			menu_show();
		}
		else if (c == 'h')
		{
			hints = !hints;
			menu_show();
		}
		else if (c == 'o' && has_midi)
		{
			any_octave = !any_octave;
			menu_show();
		}
		else if (c == 's' && has_midi)
		{
			echo = !echo;
			menu_show();
		}
		else if (c == 'q')
			leave();
		break;
	case SCREEN_PLAY:
		if (c == 'q')
			menu_show();
		else if (c == ' ')
		{
			paused = !paused;
			put(36, ROW_LABEL - 2, paused ? "PAUSED" : "      ", T_MISSED, T_CLEAR);
		}
		else if (c == 'h')
			hints = !hints;
		else if (!paused && c >= 'a' && c <= 'g')
		{
			l = (byte)(c >= 'c' ? c - 'c' : c - 'a' + 5);
			drill_answer_letter(&trainer, l);
		}
		break;
	case SCREEN_PIECE:
		piece_key(c);
		break;
	case SCREEN_LIST:
		list_key(c);
		break;
	default:
		if (c == 'h')
		{
			hints = !hints;
			row_clear(15, T_PAPER);
			put(4, 15, hints ? "Hints: on" : "Hints: off", T_INK, T_PAPER);
		}
		else if (c == 13)
			play_show();
		else if (c == 'n' && level + 1 < DRILL_LEVELS)
		{
			level++;
			play_show();
		}
		else if (c == 'q')
			menu_show();
		break;
	}
}

static void keys_poll(void)
{
	kernelNextEvent();                        /* (returns at once when there is nothing) */
	if (kernelEventData.type == kernelEvent(key.PRESSED))
	{
		if ((byte)kernelEventData.u.key.ascii != key_down)
		{
			key_down = (byte)kernelEventData.u.key.ascii;
			key_pressed(kernelEventData.u.key.ascii);
		}
	}
	else if (kernelEventData.type == kernelEvent(key.RELEASED))
	{
		if ((byte)kernelEventData.u.key.ascii == key_down)
			key_down = 0;
	}
}

/* ---- MIDI in: polled; the hardware queues up to 4095 bytes between polls ---- */
static void midi_poll(void)
{
	struct midi_event ev;
	byte budget = 64;                         /* the rest next time round: the screen must not wait */

	/* The count says whether anything has come.  The status register does not do for
	 * that: f256lib and the wiki's table have bit 1 for "nothing received", the wiki's
	 * text and the Foenijs emulator have bit 0 for "something received". */
	while (has_midi && budget-- && (PEEK(MIDI_RXD) || (PEEK(MIDI_RXD_COUNT) & 0x0f)))
	{
		if (!midi_parse_byte(&midi, PEEK(MIDI_FIFO), &ev))
			continue;
		if (ev.type == MIDI_EV_KEY_DOWN)
		{
			if (echo)
				sam(0x90, ev.a, ev.b);
			if (screen == SCREEN_PLAY && !paused)
				drill_answer_key(&trainer, ev.a);
			else if (screen == SCREEN_PIECE && !paused)
				piece_answer(ev.a, practice_key(&coach, ev.a));
		}
		else if (ev.type == MIDI_EV_KEY_UP)
		{
			if (echo)
				sam(0x80, ev.a, 0);
		}
		else if (echo)
			sam(0xb0, 64, ev.a ? 127 : 0);
	}
}

int main(int argc, char *argv[])
{
	byte now, gone;

	has_midi = platformIsWave2();
	midi_parser_init(&midi);
	display_init();
	sound_init();
	folder_find(argc, argv);
	best_load();
	menu_show();
	frame_now = kernelGetTimerAbsolute(TIMER_FRAMES);
	for (;;)
	{
		spins++;
		keys_poll();
		midi_poll();
		now = kernelGetTimerAbsolute(TIMER_FRAMES);
		gone = (byte)(now - frame_now);
		if (!gone)
			continue;
		frame_now = now;
		if (gone > 4)
			gone = 4;                             /* after a file was written, say: no burst to catch up */
		do
		{
			sound_frame();
			if (screen == SCREEN_PLAY && !paused)
				drill_tick(&trainer);
			else if (screen == SCREEN_PIECE && !paused)
				practice_frame(&coach, 16667ul);
		}
		while (--gone);
		if (screen == SCREEN_PIECE)
			piece_frame();
		else if (screen == SCREEN_PLAY)
		{
			drill_events();
			if (screen == SCREEN_PLAY)
			{
				notes_show();
				hint_show();
			}
		}
	}
	return 0;
}

#include "midi_parse.c"
#include "clock.c"
#include "practice.c"
#include "drill.c"
