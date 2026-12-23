/* A piece on the screen: the keyboard on top, the notation under it moving right to left
 * past a lit band.  Part of f256k_main.c.  The notation is a strip of 16 x 16 tiles that
 * tools/convert.py drew; here it is only scrolled.  The rules are practice.c's. */

#define PIECE_BEST_ID   0xb1
#define PIECE_TILES     0x030000ul        /* four sets of 256 tiles */
#define PIECE_MAP       0x024000ul        /* the notation */
#define PIECE_NAMES     0x02a000ul        /* the letters under the notes */
#define PIECE_COLUMNS   248               /* the widest page; a wider tile map is not shown */
#define PIECE_STEP      224               /* a page starts this many columns after the one before */
#define PIECE_PAGES     3
#define PIECE_BAND      0x023000ul        /* one 16 x 16 sprite in the band's colour */
#define PIECE_LOOP      0x023400ul        /* one 32 x 32 sprite: a line at its left edge */
#define PIECE_MARGIN    0x074000ul        /* clefs and key signature, for the left of the bitmap */
#define PIECE_MARGIN_H  174
#define PIECE_MAX       600
#define LIST_MAX        16
#define PIECE_ROWS      15

#define KEYS_X          16                /* 61 keys, C2 to C7, as on the keyboard this is for */
#define KEY_W           8
#define KEYS_Y          11
#define KEYS_H          36
#define N_WHITE         36
#define N_KEYS          61
#define FIRST_KEY       36

#define G_PAPER         GFX_PAPER
#define G_BAND          19
#define G_BLACK         20
#define G_NAME_RIGHT    21                /* the letters under the notes, in the colours of the keys (convert.py) */
#define G_NAME_LEFT     22
#define G_LOOP          23
#define G_KEY           32                /* a colour for every key: lighting one is one change of colour */
#define SPR_BAND(i)     (DRILL_SLOTS * 4 + (i))
#define N_BAND          10
#define SPR_LOOP(i)     (SPR_BAND(N_BAND) + (i))      /* four for the start of the loop, four for its end */
#define N_LOOP          8
#define LOOP_Y          70
#define SPR_MARK(i)     (SPR_LOOP(N_LOOP) + (i))      /* Tempo: how it went, above the notes that have passed */
#define N_MARK          12
#define SPR_STAR(i)     SPR_MARK(i)       /* on the results, when there are no marks */
#define MARK_RIGHT_Y    60
#define MARK_LEFT_Y     143

#define ROW_ASK         6
#define ROW_MORE        27                /* more of the keys, while paused: the lowest notes' letters come down here */
#define ROW_KEYS        28
#define ROW_STATE       29

#define LOOP_OFF        0
#define LOOP_MARKED     1                 /* the first bar is chosen, the last not yet */
#define LOOP_ON         2

#define KEY_IDLE        0
#define KEY_ASK_RIGHT   1
#define KEY_ASK_LEFT    2
#define KEY_GOOD        3
#define KEY_BAD         4

struct piece_head
{
	char     magic[4];
	uint16_t ppq, ppx;
	uint32_t tempo;
	uint16_t end, bar, n_events, columns, n_tiles, lead, beat;
	int8_t   key;               /* sharps, or flats below 0 */
	uint8_t  level;
	uint16_t margin, pages;
	char     title[32], composer[32];
};

static struct piece_head  piece;
static struct practice    coach;
struct list_entry               /* a piece on the card */
{
	char file[16];              /* without the .pcs */
	char title[32], composer[32];
	byte level, stars;
};

#pragma bss(tables)
static struct piece_event piece_events[PIECE_MAX];
static uint8_t            piece_marks[PIECE_MAX];
static struct list_entry  card_list[LIST_MAX];
#pragma bss(bss)

struct piece_best               /* one for each choice of hands */
{
	byte stars, mode, accuracy, scale;
};
static struct piece_best  results[3];     /* (not "piece_best": see "trainer") */

static byte list_count, list_read, loaded_entry;  /* loaded_entry: from 1 */
static uint16_t page_size;                /* bytes of one page of a tile map */
static byte page_shown;
static uint16_t playhead, clef_box;       /* where they are depends on the key signature */
static byte piece_mode = PRACTICE_WAIT, piece_hands = PRACTICE_RIGHT, piece_scale = 100;
static byte key_shown[N_KEYS], good_key, good_frames, bad_key, bad_frames;
static byte key_names = 1, note_names = 1;
static byte shown_verdicts, shown_counting, panel, advice;     /* advice: the bar the results say to repeat, 0 none */
static byte piece_ended, asked_stale, piece_metronome, loop_state, shown_passes;
static uint16_t loop_first, loop_last;    /* bars, from 1 */
static uint16_t shown_bar, piece_right, piece_wrong;
static byte load_buf[240];

/* ---- the file ---- */
static byte piece_read_far(uint8_t *fd, uint32_t to, uint32_t left)
{
	uint16_t n;

	while (left)
	{
		n = left > sizeof(load_buf) ? sizeof(load_buf) : (uint16_t)left;
		if (fileRead(load_buf, 1, n, fd) != (int16_t)n)
			return 0;
		POKE(DMA_CTRL, DMA_CTRL_2D | DMA_CTRL_ENABLE);
		POKEA(DMA_SRC_ADDR, (uint32_t)(uint16_t)load_buf);
		POKEA(DMA_DST_ADDR, to);
		POKEW(DMA_WIDTH, n);
		POKEW(DMA_HEIGHT, 1);
		POKEW(DMA_STRIDE_SRC, n);
		POKEW(DMA_STRIDE_DST, n);
		dma_run(DMA_CTRL_2D | DMA_CTRL_ENABLE);
		to += n;
		left -= n;
	}
	return 1;
}

/* The same into the program's own memory.  In pieces: the kernel takes a length of one
 * byte, and f256lib's fileRead() passes a longer one on cut short. */
static byte piece_read(uint8_t *fd, byte *to, uint16_t left)
{
	byte n;

	while (left)
	{
		n = left > sizeof(load_buf) ? sizeof(load_buf) : (byte)left;
		if (fileRead(to, 1, n, fd) != (int16_t)n)
			return 0;
		to += n;
		left -= n;
	}
	return 1;
}

static const char *entry_file(const struct list_entry *e, const char *ending)
{
	static char name[24];
	byte n = 0, i;

	for (i = 0; e->file[i]; i++)
		name[n++] = e->file[i];
	for (i = 0; ending[i]; i++)
		name[n++] = ending[i];
	name[n] = 0;
	return name;
}

/* The best results in a piece are in a .dat of the same name. */
static void piece_best_load(const struct list_entry *e)
{
	byte buffer[1 + sizeof(results)], i;
	uint8_t *fd;

	for (i = 0; i < sizeof(results); i++)
		((byte *)results)[i] = 0;
	fd = fileOpen(entry_file(e, ".dat"), "r");
	if (!fd)
		return;
	if (fileRead(buffer, 1, sizeof(buffer), fd) == (int16_t)sizeof(buffer) && buffer[0] == PIECE_BEST_ID)
		for (i = 0; i < sizeof(results); i++)
			((byte *)results)[i] = buffer[1 + i];
	fileClose(fd);
}

static void piece_best_save(void)
{
	byte buffer[1 + sizeof(results)], i;
	struct list_entry *e = &card_list[loaded_entry - 1];
	uint8_t *fd = fileOpen(entry_file(e, ".dat"), "w");

	for (i = 0; i < 3; i++)
		if (results[i].stars > e->stars)
			e->stars = results[i].stars;
	if (!fd)
		return;
	buffer[0] = PIECE_BEST_ID;
	for (i = 0; i < sizeof(results); i++)
		buffer[1 + i] = ((byte *)results)[i];
	fileWrite(buffer, 1, sizeof(buffer), fd);
	fileClose(fd);
}

static byte put_stars(byte col, byte row, byte stars)
{
	while (stars--)
		col = put(col, row, "*", T_MISSED, T_PAPER);
	return (byte)(col + 1);
}

static byte piece_head_read(uint8_t *fd)
{
	return fileRead(&piece, 1, sizeof(piece), fd) == (int16_t)sizeof(piece) && piece.magic[0] == 'P' && piece.magic[1] == 'C'
	       && piece.magic[2] == 'S' && piece.magic[3] == '3' && piece.n_events <= PIECE_MAX && piece.n_tiles <= 1024
	       && piece.columns <= PIECE_COLUMNS && piece.pages <= PIECE_PAGES;
}

static byte piece_load(byte entry)        /* from 1 */
{
	uint8_t *fd;
	byte ok = 0;

	if (loaded_entry == entry)
		return 1;
	loaded_entry = 0;
	fd = fileOpen(entry_file(&card_list[entry - 1], ".pcs"), "r");
	if (!fd)
		return 0;
	if (piece_head_read(fd) && piece_read(fd, (byte *)piece_events, piece.n_events * sizeof(struct piece_event)))
	{
		page_size = piece.columns * (PIECE_ROWS * 2);
		ok = piece_read_far(fd, PIECE_MAP, page_size * piece.pages)
		     && piece_read_far(fd, PIECE_NAMES, page_size * piece.pages)
		     && piece_read_far(fd, PIECE_TILES, (uint32_t)piece.n_tiles << 8)
		     && piece_read_far(fd, PIECE_MARGIN, (uint32_t)piece.margin * PIECE_MARGIN_H);
	}
	fileClose(fd);
	if (!ok)
		return 0;
	piece_best_load(&card_list[entry - 1]);
	loaded_entry = entry;
	loop_state = LOOP_OFF;
	piece_scale = 100;
	clef_box = piece.margin;
	playhead = piece.margin > 60 ? piece.margin + 40 : 100;
	return 1;
}

/* ---- the pieces on the card: every .pcs file, the easy ones first ---- */
static byte list_before(const struct list_entry *a, const struct list_entry *b)
{
	byte i;

	if (a->level != b->level)
		return a->level < b->level;
	for (i = 0; i < 31 && a->title[i] == b->title[i]; i++)
		;
	return a->title[i] < b->title[i];
}

/* The length of a piece's file name without its .pcs; 0 when it is something else. */
static byte piece_file(const char *name)
{
	static const char ending[5] = { '.', 'p', 'c', 's', 0 };
	byte n = 0, i;
	char c;

	if (name[0] == '.')                       /* (a Mac leaves ._name files) */
		return 0;
	while (name[n] && name[n] != '.')
		if (++n > 15)
			return 0;
	for (i = 0; i < 5; i++)
	{
		c = name[(byte)(n + i)];
		if (c >= 'A' && c <= 'Z')
			c = (char)(c + 32);
		if (c != ending[i])
			return 0;
	}
	return n;
}

static void list_fill(void)
{
	static struct list_entry spare;       /* (big for the stack) */
	fileDirEntT *found;
	struct list_entry *e;
	uint8_t *fd;
	char *dir = fileOpenDir("");
	byte n, i, k;

	list_count = 0;
	if (!dir)
		return;
	while ((found = fileReadDir(dir)) != 0)       /* the names first: one thing at a time for the card */
	{
		n = piece_file(found->d_name);
		if (!n || list_count == LIST_MAX)
			continue;
		e = &card_list[list_count++];
		for (i = 0; i < n; i++)
			e->file[i] = found->d_name[i];
		e->file[n] = 0;
	}
	fileCloseDir(dir);
	for (k = 0; k < list_count; )
	{
		e = &card_list[k];
		fd = fileOpen(entry_file(e, ".pcs"), "r");
		i = fd && piece_head_read(fd);
		if (fd)
			fileClose(fd);
		if (!i)                               /* damaged, or from another version */
		{
			list_count--;
			*e = card_list[list_count];
			continue;
		}
		for (i = 0; i < 32; i++)
		{
			e->title[i] = piece.title[i];
			e->composer[i] = piece.composer[i];
		}
		e->level = piece.level;
		piece_best_load(e);
		e->stars = 0;
		for (i = 0; i < 3; i++)
			if (results[i].stars > e->stars)
				e->stars = results[i].stars;
		k++;
	}
	for (k = 1; k < list_count; k++)
		for (i = k; i && list_before(&card_list[i], &card_list[i - 1]); i--)
		{
			spare = card_list[i];
			card_list[i] = card_list[i - 1];
			card_list[i - 1] = spare;
		}
}

static void list_show(void)
{
	static const char *const levels[4] = { "", "First pieces", "Easy", "Getting there" };
	byte i, row = 3, level = 0;

	screen = SCREEN_LIST;
	notes_hide();
	title(0);
	put(16, ROW_TITLE, "Pieces      ", T_BAR_INK, T_BAR);
	rows_clear(1, 29, T_PAPER);
	if (!list_read)
	{
		put(4, 3, "Looking at the card ...", T_DIM, T_PAPER);
		list_fill();
		loaded_entry = 0;                     /* its header was read over */
		list_read = 1;
		row_clear(3, T_PAPER);
	}
	if (!list_count)
		put(4, 3, "No pieces on the card. Copy the .pcs files next to coach.pgz.", T_MISSED, T_PAPER);
	for (i = 0; i < list_count; i++)
	{
		if (card_list[i].level != level)
		{
			level = card_list[i].level;
			if (i)
				row++;
			put(4, row++, levels[level < 4 ? level : 3], T_DIM, T_PAPER);
		}
		textSetCharAndAttrAt(6, row, (char)('A' + i), (byte)((T_MISSED << 4) | T_PAPER));
		put(9, row, card_list[i].title, T_INK, T_PAPER);
		put(42, row, card_list[i].composer, T_DIM, T_PAPER);
		put_stars(75, row, card_list[i].stars);
		row++;
	}
	put(4, 28, "Press a letter to play the piece    Q menu", T_INK, T_PAPER);
}

/* ---- the keyboard ---- */
static byte key_is_black(byte key)
{
	static const byte black[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };

	return black[(byte)(key + FIRST_KEY) % 12];
}

static void key_colour(byte key, byte state)
{
	static const byte lit[5][3] = {
		{ 0xff, 0xff, 0xff }, { 0x30, 0x80, 0xf0 }, { 0xf0, 0x90, 0x20 }, { 0x20, 0xb0, 0x48 }, { 0xe0, 0x28, 0x28 } };

	if (state == KEY_IDLE && key_is_black(key))
		graphicsDefineColor(CLUT_INK, (byte)(G_KEY + key), 0x20, 0x20, 0x28);
	else
		graphicsDefineColor(CLUT_INK, (byte)(G_KEY + key), lit[state][0], lit[state][1], lit[state][2]);
	key_shown[key] = state;
}

/* The letters on the white keys, or the keys' own colour where they were. */
static void keyboard_names(void)
{
	static byte cell[35];
	const uint8_t *letter;
	byte key, i;
	uint16_t x = KEYS_X;

	for (key = 0; key < N_KEYS; key++)
	{
		if (key_is_black(key))
			continue;
		letter = gfx_letters + (uint16_t)drill_letter((byte)(key + FIRST_KEY)) * 35;
		for (i = 0; i < 35; i++)
			cell[i] = key_names && letter[i] ? G_BLACK : (byte)(G_KEY + key);
		stamp((uint32_t)(uint16_t)cell, 5, 7, x + 1, KEYS_Y + 26);
		x += KEY_W;
	}
}

static void keyboard_draw(void)
{
	byte key;
	uint16_t x = KEYS_X;

	fill(KEYS_X - 1, KEYS_Y - 1, N_WHITE * KEY_W + 1, KEYS_H + 2, G_BLACK);
	for (key = 0; key < N_KEYS; key++)
	{
		key_colour(key, KEY_IDLE);
		if (!key_is_black(key))
		{
			fill(x, KEYS_Y, KEY_W - 1, KEYS_H, (byte)(G_KEY + key));
			x += KEY_W;
		}
	}
	x = KEYS_X;
	for (key = 0; key < N_KEYS; key++)            /* the black keys over them, at the edge of the next white one */
		if (key_is_black(key))
		{
			fill(x - 4, KEYS_Y, 7, 22, G_BLACK);
			fill(x - 3, KEYS_Y, 5, 21, (byte)(G_KEY + key));
		}
		else
			x += KEY_W;
	keyboard_names();
}

static void keyboard_show(void)
{
	static byte want[N_KEYS];
	byte i, key;

	for (i = 0; i < N_KEYS; i++)
		want[i] = midi_key_held(&midi, (byte)(i + FIRST_KEY)) ? KEY_GOOD : KEY_IDLE;
	if (coach.mode == PRACTICE_LISTEN)
	{
		for (i = 0; i < PRACTICE_VOICES; i++)
			if (coach.voice_pitch[i])
				want[(byte)(coach.voice_pitch[i] - FIRST_KEY)] = coach.voice_hand[i] == PRACTICE_RIGHT ? KEY_ASK_RIGHT : KEY_ASK_LEFT;
	}
	else
		for (i = 0; i < coach.n_want; i++)
			if (!coach.want_done[i])
				want[(byte)(coach.want_pitch[i] - FIRST_KEY)] = coach.want_hand[i] == PRACTICE_RIGHT ? KEY_ASK_RIGHT : KEY_ASK_LEFT;
	if (good_frames)
	{
		good_frames--;
		want[good_key] = KEY_GOOD;
	}
	if (bad_key < N_KEYS && (bad_frames || midi_key_held(&midi, (byte)(bad_key + FIRST_KEY))))
		want[bad_key] = KEY_BAD;              /* red for a moment, and for as long as it is held */
	if (bad_frames)
		bad_frames--;
	for (key = 0; key < N_KEYS; key++)
		if (want[key] != key_shown[key])
			key_colour(key, want[key]);
}

/* ---- the words ---- */
static const char *hands_name(void)
{
	return piece_hands == PRACTICE_BOTH ? "both hands" : piece_hands == PRACTICE_RIGHT ? "right hand" : "left hand";
}

static void piece_state(void)
{
	byte col;

	row_clear(ROW_STATE, T_BAR);
	put(1, ROW_STATE, piece_mode == PRACTICE_WAIT ? "WAIT" : piece_mode == PRACTICE_TEMPO ? "TEMPO" : "LISTEN", T_BAR_INK, T_BAR);
	put(9, ROW_STATE, piece_mode == PRACTICE_LISTEN ? "" : hands_name(), T_BAR_INK, T_BAR);
	col = put(21, ROW_STATE, "speed ", T_BAR_INK, T_BAR);
	col = put_number(col, ROW_STATE, piece_scale, T_BAR_INK, T_BAR);
	put(col, ROW_STATE, "%", T_BAR_INK, T_BAR);
	col = put(33, ROW_STATE, "bar ", T_BAR_INK, T_BAR);
	col = put_number(col, ROW_STATE, shown_bar, T_BAR_INK, T_BAR);
	col = put(col, ROW_STATE, " of ", T_BAR_INK, T_BAR);
	put_number(col, ROW_STATE, piece.end / piece.bar, T_BAR_INK, T_BAR);
	if (loop_state != LOOP_OFF)
	{
		col = put(47, ROW_STATE, "loop ", T_BAR_INK, T_BAR);
		col = put_number(col, ROW_STATE, loop_first, T_BAR_INK, T_BAR);
		col = put(col, ROW_STATE, "-", T_BAR_INK, T_BAR);
		if (loop_state == LOOP_ON)
			put_number(col, ROW_STATE, loop_last, T_BAR_INK, T_BAR);
		else
			put(col, ROW_STATE, "?", T_BAR_INK, T_BAR);
	}
	if (piece_mode != PRACTICE_LISTEN)
	{
		col = put(60, ROW_STATE, "right ", T_BAR_INK, T_BAR);
		put_number(col, ROW_STATE, coach.right, T_BAR_INK, T_BAR);
		col = put(70, ROW_STATE, "wrong ", T_BAR_INK, T_BAR);
		put_number(col, ROW_STATE, coach.wrong, T_BAR_INK, T_BAR);
	}
	piece_right = coach.right;
	piece_wrong = coach.wrong;
}

static void beat_show(void)
{
	if (coach.beat && (piece_metronome || (coach.count && piece_mode == PRACTICE_TEMPO)))
	{
		put(60, ROW_ASK, "beat ", T_DIM, T_CLEAR);
		put_number(65, ROW_ASK, coach.beat, T_INK, T_CLEAR);
	}
}

/* The line under the keyboard: with hints on the names of the notes to play, then how
 * the loop is getting on. */
static void piece_ask(void)
{
	static const char *const verdicts[5] = { "", "on time", "early", "late", "missed" };
	byte i, col;

	asked_stale = 0;
	row_clear(ROW_ASK, T_CLEAR);
	row_clear(ROW_MORE, T_CLEAR);
	if (paused)
	{
		put(70, ROW_ASK, "PAUSED", T_MISSED, T_CLEAR);
		put(1, ROW_MORE, "H name the next note   K letters on the keys   N letters under the notes", T_DIM, T_PAPER);
	}
	beat_show();
	if (piece_mode == PRACTICE_TEMPO)
		put(50, ROW_ASK, verdicts[coach.verdict], coach.verdict == PRACTICE_ON_TIME ? T_RIGHT
		    : coach.verdict == PRACTICE_MISSED ? T_WRONG : T_MISSED, T_CLEAR);
	if (loop_state == LOOP_MARKED)
		put(24, ROW_ASK, "Go to the last bar, then press L", T_MISSED, T_CLEAR);
	else if (loop_state == LOOP_ON && coach.passes)
	{
		col = put(24, ROW_ASK, "Round ", T_DIM, T_CLEAR);
		col = put_number(col, ROW_ASK, coach.passes + 1, T_DIM, T_CLEAR);
		if (piece_mode != PRACTICE_LISTEN)
		{
			col = put(col, ROW_ASK, ", last ", T_DIM, T_CLEAR);
			col = put_number(col, ROW_ASK, coach.last, coach.last >= 90 ? T_RIGHT : T_MISSED, T_CLEAR);
			put(col, ROW_ASK, "%", T_DIM, T_CLEAR);
		}
	}
	col = 7;
	if (!hints || piece_mode == PRACTICE_LISTEN || !coach.left)
		return;
	put(1, ROW_ASK, "Play", T_INK, T_CLEAR);
	for (i = 0; i < coach.n_want; i++)
		if (!coach.want_done[i])
		{
			textSetCharAndAttrAt(col, ROW_ASK, letter_names[practice_name(coach.want_pitch[i], coach.flats)], (byte)((T_HINT_INK << 4) | T_HINT));
			if (key_is_black((byte)(coach.want_pitch[i] - FIRST_KEY)))
				textSetCharAndAttrAt(++col, ROW_ASK, coach.flats ? 'b' : '#', (byte)((T_HINT_INK << 4) | T_HINT));
			col += 2;
		}
}

/* ---- the coach's notes: MIDI channel 2, or the second PSG voice ---- */
static void coach_sounds(void)
{
	byte s;

	while ((s = practice_next_sound(&coach)) != 0)
		if (has_midi)
			sam((byte)(s & 0x80 ? 0x81 : 0x91), (byte)(s & 0x7f), (byte)(s & 0x80 ? 0 : 80));
		else if (s & 0x80)
			psg_off(1);
		else
			psg_tone(1, psg_divider(s), 4);
}

static void coach_click(void)
{
	byte click = practice_click(&coach);

	if (!click)
		return;
	if (has_midi)
		sam(0x99, click == 2 ? 76 : 77, click == 2 ? 120 : 90);      /* channel 10: the wood blocks */
	else
		knock(click == 2 ? 60 : 90, 2);
	beat_show();
}

/* ---- starting, showing, leaving ---- */
static uint16_t bar_now(void)             /* from 1 */
{
	return (uint16_t)(coach.clock.tick >= piece.end ? piece.end / piece.bar : coach.clock.tick / piece.bar + 1);
}

/* The ends of the loop, on the bar lines. */
static void loop_marks(void)
{
	byte i, end, on;
	int16_t x = 0;

	for (end = 0; end < 2; end++)
	{
		on = end ? loop_state == LOOP_ON : loop_state != LOOP_OFF;
		if (on)
		{
			x = (int16_t)((int32_t)(end ? loop_last : loop_first - 1) * piece.bar * piece.ppx / piece.ppq
			    - (int32_t)(coach.clock.tick * piece.ppx / piece.ppq)) + playhead - 15;
			on = x > 0 && x < (int16_t)SCREEN_W;
		}
		for (i = 0; i < 4; i++)
		{
			if (on)
				spriteSetPosition(SPR_LOOP(end * 4 + i), (uint16_t)(x + 32), (uint16_t)(LOOP_Y + i * 32 + 32));
			spriteSetVisible(SPR_LOOP(end * 4 + i), on);
		}
	}
}

/* Tempo: a sprite above each note that has been played or missed and is still in sight. */
static void marks_show(void)
{
	static const byte colour[5] = { 0, CLUT_RIGHT, CLUT_MISSED, CLUT_MISSED, CLUT_WRONG };
	const struct piece_event *e;
	byte n = 0, mark;
	uint16_t i = coach.due;
	int16_t x;

	if (piece_mode == PRACTICE_TEMPO)
	{
		for (; i < piece.n_events && piece_events[i].tick < coach.clock.tick + coach.near_all; i++)
			;                             /* some may have been played a little early */
		while (i-- && n < N_MARK)
		{
			e = &piece_events[i];
			x = (int16_t)(((int32_t)e->tick - (int32_t)coach.clock.tick) * piece.ppx / piece.ppq) + playhead - 4;
			if (x < (int16_t)clef_box + 2)
				break;
			mark = (byte)(piece_marks[i] & 15);
			if (!mark)
				continue;
			spriteDefine(SPR_MARK(n), GFX_MARKS + (uint16_t)(mark - 1) * 64, 8, colour[mark], 0);
			spriteSetPosition(SPR_MARK(n), (uint16_t)(x + 32), (e->hand == PRACTICE_RIGHT ? MARK_RIGHT_Y : MARK_LEFT_Y) + 32);
			spriteSetVisible(SPR_MARK(n), true);
			n++;
		}
	}
	for (; n < N_MARK; n++)
		spriteSetVisible(SPR_MARK(n), false);
}

static void piece_scroll(void)
{
	uint16_t x = (uint16_t)(piece.lead - playhead + coach.clock.tick * piece.ppx / piece.ppq);
	uint16_t column = x >> 4;
	byte page = 0;

	while (column >= PIECE_STEP && page + 1 < piece.pages)
	{
		column -= PIECE_STEP;
		page++;
	}
	if (page != page_shown)
	{
		page_shown = page;
		POKEA(VKY_TM0_ADDR_L, PIECE_MAP + (uint32_t)page * page_size);
		POKEA(VKY_TM1_ADDR_L, PIECE_NAMES + (uint32_t)page * page_size);
	}
	tileSetScroll(0, (byte)(x & 15), column, 0, 0);
	tileSetScroll(1, (byte)(x & 15), column, 0, 0);
	loop_marks();
	marks_show();
}

/* ---- how it went ---- */
static void panel_show(byte on)           /* the paper the results are on, instead of the notation */
{
	byte i;

	panel = on;
	rows_clear(7, 26, on ? T_PAPER : T_CLEAR);
	tileSetVisible(0, !on);
	tileSetVisible(1, !on && note_names);
	for (i = 0; i < N_BAND; i++)
		spriteSetVisible(SPR_BAND(i), !on);
	for (i = 0; i < N_LOOP + N_MARK; i++)
		spriteSetVisible(SPR_LOOP(i), false);
}

static byte slower(void)
{
	return (byte)(piece_scale > 70 ? piece_scale - 20 : 50);
}

/* Is this better than the best so far?  Stars count first, then playing in time, then
 * accuracy and speed together. */
static byte best_beaten(const struct piece_best *b, byte stars, byte accuracy)
{
	if (stars != b->stars)
		return stars > b->stars;
	if (piece_mode != b->mode)
		return piece_mode > b->mode;
	return (uint16_t)accuracy * coach.slowest > (uint16_t)b->accuracy * b->scale;
}

static void piece_title(void)
{
	title(0);
	put(16, ROW_TITLE, "            ", T_BAR_INK, T_BAR);
	put(16, ROW_TITLE, piece.title, T_BAR_INK, T_BAR);
	put(48, ROW_TITLE, piece.composer, T_BAR_INK, T_BAR);
}

static void piece_result(void)
{
	static const char *const named[5] = { " extra", " on time", " early", " late", " missed" };
	static const byte order[5] = { PRACTICE_ON_TIME, PRACTICE_EARLY, PRACTICE_LATE, PRACTICE_MISSED, PRACTICE_EXTRA };
	struct piece_best *b = &results[piece_hands - 1];
	byte accuracy = practice_accuracy(&coach), stars = practice_stars(&coach), bars[PRACTICE_WORST], n, i, col;

	row_clear(ROW_ASK, T_CLEAR);
	panel_show(1);
	rows_clear(8, 12, T_PAPER);
	for (i = 0; i < 3; i++)
	{
		for (n = 9; n < 12; n++)              /* a window for each star */
			textFillBox((byte)(50 + i * 8), n, (byte)(50 + i * 8 + 5), n, ' ', T_INK, T_CLEAR);
		spriteDefine(SPR_STAR(i), i < stars ? GFX_STAR : GFX_STAR_OFF, 24, i < stars ? CLUT_MISSED : CLUT_INK, 0);
		spriteSetPosition(SPR_STAR(i), 200 + i * 32 + 32, 72 + 32);
		spriteSetVisible(SPR_STAR(i), true);
	}
	col = put(4, 9, hands_name(), T_INK, T_PAPER);
	col = put(col, 9, piece_mode == PRACTICE_TEMPO ? ", Tempo at " : ", Wait at ", T_INK, T_PAPER);
	col = put_number(col, 9, coach.slowest, T_INK, T_PAPER);
	put(col, 9, "% speed", T_INK, T_PAPER);
	col = put(4, 11, "Score ", T_INK, T_PAPER);
	col = put_number(col, 11, accuracy, T_INK, T_PAPER);
	put(col, 11, "%", T_INK, T_PAPER);

	if (piece_mode == PRACTICE_TEMPO)
	{
		for (i = 0, col = 4; i < 5; i++)
			if (coach.tally[order[i]])
			{
				if (col > 4)
					col = put(col, 13, ", ", T_INK, T_PAPER);
				col = put_number(col, 13, coach.tally[order[i]], T_INK, T_PAPER);
				col = put(col, 13, named[order[i]], T_INK, T_PAPER);
			}
		if (coach.tally[PRACTICE_EARLY] >= 3 && coach.tally[PRACTICE_EARLY] > coach.tally[PRACTICE_LATE] * 2)
			put(4, 14, "You tend to play early: wait for the band.", T_DIM, T_PAPER);
		else if (coach.tally[PRACTICE_LATE] >= 3 && coach.tally[PRACTICE_LATE] > coach.tally[PRACTICE_EARLY] * 2)
			put(4, 14, "You tend to play late: read a note ahead.", T_DIM, T_PAPER);
	}
	else
	{
		col = put_number(4, 13, coach.right, T_INK, T_PAPER);
		col = put(col, 13, " right, ", T_INK, T_PAPER);
		col = put_number(col, 13, coach.wrong, T_INK, T_PAPER);
		put(col, 13, " wrong", T_INK, T_PAPER);
	}

	if (coach.skipped)
		put(4, 16, "Not played straight through, so not kept as a best result.", T_DIM, T_PAPER);
	else if (accuracy && best_beaten(b, stars, accuracy))
	{
		put(4, 16, b->accuracy ? "Your best yet!" : "Your first result, saved.", T_RIGHT, T_PAPER);
		b->stars = stars;
		b->mode = piece_mode;
		b->accuracy = accuracy;
		b->scale = coach.slowest;
		piece_best_save();
		piece_title();                        /* see best_save() */
	}
	else if (b->accuracy)
	{
		col = put(4, 16, "Your best: ", T_DIM, T_PAPER);
		if (b->stars)
			col = put_stars(col, 16, b->stars);
		col = put_number(col, 16, b->accuracy, T_DIM, T_PAPER);
		col = put(col, 16, b->mode == PRACTICE_TEMPO ? "% in Tempo at " : "% in Wait at ", T_DIM, T_PAPER);
		col = put_number(col, 16, b->scale, T_DIM, T_PAPER);
		put(col, 16, "% speed", T_DIM, T_PAPER);
	}

	advice = 0;
	n = practice_worst(&coach, bars);
	if (n)
	{
		col = put(4, 18, n > 1 ? "Hardest bars: " : "Hardest bar: ", T_INK, T_PAPER);
		for (i = 0; i < n; i++)
		{
			if (i)
				col = put(col, 18, ", ", T_INK, T_PAPER);
			col = put_number(col, 18, bars[i], T_INK, T_PAPER);
		}
		advice = bars[0];                     /* with the bar after it, or before it at the end of the piece */
		if (advice > 1 && (uint16_t)advice * piece.bar >= piece.end)
			advice--;
		col = put(4, 21, "L       practise bars ", T_INK, T_PAPER);
		col = put_number(col, 21, advice, T_INK, T_PAPER);
		col = put(col, 21, " and ", T_INK, T_PAPER);
		col = put_number(col, 21, advice + 1, T_INK, T_PAPER);
		col = put(col, 21, " at ", T_INK, T_PAPER);
		col = put_number(col, 21, slower(), T_INK, T_PAPER);
		put(col, 21, "% speed", T_INK, T_PAPER);
	}
	put(4, 22, piece_mode == PRACTICE_WAIT ? "W       play it in time, without waiting" : "W       hear it", T_INK, T_PAPER);
	put(4, 23, "RETURN  play it again", T_INK, T_PAPER);
}

static void piece_begin(void)
{
	if (panel)
		panel_show(0);
	practice_silence(&coach);
	coach_sounds();
	practice_start(&coach, piece_events, piece_marks, piece.n_events, piece.end, piece.bar, piece.ppq, piece.tempo, piece_mode, piece_hands);
	coach.any_octave = any_octave;
	practice_speed(&coach, piece_scale);
	coach.metronome = piece_metronome;
	coach.flats = piece.key < 0;
	coach.beat_ticks = piece.beat;
	if (loop_state == LOOP_ON)
		practice_range(&coach, (uint16_t)((loop_first - 1) * piece.bar), (uint16_t)(loop_last * piece.bar), 1);
	else
		practice_range(&coach, 0, piece.end, 0);
	paused = piece_ended = good_frames = bad_frames = shown_passes = shown_verdicts = shown_counting = 0;
	bad_key = 255;
	shown_bar = bar_now();
	piece_scroll();
	row_clear(ROW_KEYS, T_CLEAR);
	put(1, ROW_KEYS, "SPACE pause  W mode  R hands  L loop  M beat  ARROWS bar/speed  HKN letters  Q", T_DIM, T_CLEAR);
	piece_state();
	piece_ask();
}

static void piece_show(void)
{
	byte i;

	notes_hide();
	piece_title();
	rows_clear(1, 28, T_CLEAR);

	graphicsDefineColor(CLUT_INK, G_BAND, 0xff, 0xdc, 0x90);
	graphicsDefineColor(CLUT_INK, G_BLACK, 0x20, 0x20, 0x28);
	graphicsDefineColor(CLUT_INK, G_LOOP, 0x20, 0xa0, 0x40);
	graphicsDefineColor(CLUT_INK, G_NAME_RIGHT, 0x10, 0x58, 0xc8);
	graphicsDefineColor(CLUT_INK, G_NAME_LEFT, 0xb8, 0x58, 0x00);
	fill(0, 0, SCREEN_W, 240, 0);
	keyboard_draw();
	stamp(PIECE_MARGIN, piece.margin, PIECE_MARGIN_H, 0, KEYS_Y + KEYS_H + 2);     /* the clefs stay; the notes go by behind them */

	POKE(DMA_CTRL, DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
	POKE(DMA_FILL_VAL, G_BAND);
	POKEA(DMA_DST_ADDR, PIECE_BAND);
	POKEW(DMA_WIDTH, 16);
	POKEW(DMA_HEIGHT, 16);
	POKEW(DMA_STRIDE_DST, 16);
	dma_run(DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
	for (i = 0; i < N_BAND; i++)
	{
		spriteDefine(SPR_BAND(i), PIECE_BAND, 16, CLUT_INK, 3);    /* behind everything */
		spriteSetPosition(SPR_BAND(i), playhead - 8 + 32, (uint16_t)(58 + i * 16 + 32));
		spriteSetVisible(SPR_BAND(i), true);
	}
	POKE(DMA_FILL_VAL, 0);
	POKEA(DMA_DST_ADDR, PIECE_LOOP);
	POKEW(DMA_WIDTH, 32);
	POKEW(DMA_HEIGHT, 32);
	POKEW(DMA_STRIDE_DST, 32);
	dma_run(DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
	POKE(DMA_FILL_VAL, G_LOOP);
	POKEW(DMA_WIDTH, 3);
	dma_run(DMA_CTRL_2D | DMA_CTRL_FILL | DMA_CTRL_ENABLE);
	for (i = 0; i < N_LOOP; i++)
		spriteDefine(SPR_LOOP(i), PIECE_LOOP, 32, CLUT_INK, 3);
	for (i = 0; i < 4; i++)
		tileDefineTileSet(i, PIECE_TILES + ((uint32_t)i << 16), false);
	tileDefineTileMap(0, PIECE_MAP, 16, piece.columns, PIECE_ROWS);
	tileDefineTileMap(1, PIECE_NAMES, 16, piece.columns, PIECE_ROWS);
	page_shown = 0;
	tileSetVisible(0, true);
	tileSetVisible(1, note_names);
	POKE(VKY_LAYER_CTRL_0, 0x50);             /* bitmap 0 in front, then the names (tile map 1) ... */
	POKE(VKY_LAYER_CTRL_1, 0x04);             /* ... then the notation (tile map 0) */
	POKE(VKY_MSTR_CTRL_0, VIDEO_MODE | 0x10);
	screen = SCREEN_PIECE;
	piece_begin();
}

static void piece_leave(void)
{
	byte i;

	practice_silence(&coach);
	coach_sounds();
	tileSetVisible(0, false);
	tileSetVisible(1, false);
	for (i = 0; i < N_BAND; i++)
		spriteSetVisible(SPR_BAND(i), false);
	for (i = 0; i < N_LOOP + N_MARK; i++)
		spriteSetVisible(SPR_LOOP(i), false);
	panel = 0;
	POKE(VKY_MSTR_CTRL_0, VIDEO_MODE);
	POKE(VKY_LAYER_CTRL_0, 0x10);
	POKE(VKY_LAYER_CTRL_1, 0x02);
	draw_staff();
	list_show();
}

static void piece_frame(void)
{
	uint16_t bar;

	if (panel)
		return;
	coach_sounds();
	coach_click();
	piece_scroll();
	keyboard_show();
	bar = bar_now();
	if (coach.passes != shown_passes)
	{
		shown_passes = coach.passes;
		asked_stale = 1;
	}
	if (coach.verdicts != shown_verdicts || (coach.count != 0) != shown_counting)
	{
		shown_verdicts = coach.verdicts;
		shown_counting = coach.count != 0;
		asked_stale = 1;
	}
	if (bar != shown_bar || coach.right != piece_right || coach.wrong != piece_wrong)
	{
		shown_bar = bar;
		piece_state();
	}
	if (asked_stale)
		piece_ask();
	if (coach.done && !piece_ended)
	{
		piece_ended = 1;
		if (piece_mode != PRACTICE_LISTEN)
			piece_result();
		else
		{
			row_clear(ROW_ASK, T_CLEAR);
			put(1, ROW_ASK, "The end.  W to play it yourself, RETURN to hear it again", T_RIGHT, T_CLEAR);
		}
	}
}

/* ---- what the player does ---- */
static void piece_answer(byte pitch, byte result)
{
	if (result == 1)
	{
		good_key = (byte)(pitch - FIRST_KEY);
		good_frames = 12;
		if (bad_key == good_key)
			bad_key = 255;
	}
	else if (result == 0)
	{
		bad_key = (byte)(pitch - FIRST_KEY);
		bad_frames = 20;
		knock(900, 6);
	}
	asked_stale = 1;
}

static void piece_letter(byte letter)
{
	byte pitch = practice_letter(&coach, letter);

	if (pitch == 255)
		return;
	if (pitch)
		note_sound(pitch);
	piece_answer(pitch ? pitch : 255, pitch != 0);
}

/* L: this bar is the loop's first; then: this bar is its last; then: no loop. */
static void loop_key(void)
{
	uint16_t bar = bar_now();

	if (panel)                                /* the results said what to practise */
	{
		if (!advice)
			return;
		loop_first = advice;
		loop_last = (uint16_t)(advice + 1) * piece.bar > piece.end ? advice : advice + 1;
		loop_state = LOOP_ON;
		piece_scale = slower();
		piece_begin();
		return;
	}
	if (loop_state == LOOP_OFF)
	{
		loop_first = bar;
		loop_state = LOOP_MARKED;
	}
	else if (loop_state == LOOP_MARKED)
	{
		loop_last = bar;
		if (bar < loop_first)
		{
			loop_last = loop_first;
			loop_first = bar;
		}
		loop_state = LOOP_ON;
		piece_begin();
		return;
	}
	else
	{
		loop_state = LOOP_OFF;
		practice_unloop(&coach);
	}
	piece_state();
	piece_ask();
}

static void piece_key(char c)
{
	switch (c)
	{
	case 'q':
		piece_leave();
		break;
	case ' ':
		if (piece_ended)
			break;
		paused = !paused;
		if (paused)
		{
			practice_silence(&coach);
			coach_sounds();
		}
		else
			practice_resume(&coach);
		piece_ask();
		break;
	case 'l':
		loop_key();
		break;
	case 'm':
		piece_metronome = coach.metronome = !piece_metronome;
		if (!piece_ended)
			piece_ask();
		break;
	case KEY_LEFT:
	case KEY_RIGHT:
		practice_step(&coach, c == KEY_RIGHT);
		if (panel && !coach.done)
			panel_show(0);
		coach_sounds();
		if (!coach.done)
			piece_ended = 0;
		piece_state();
		if (!piece_ended)
			piece_ask();
		break;
	case 'w':
		piece_mode = piece_mode == PRACTICE_WAIT ? PRACTICE_TEMPO : piece_mode == PRACTICE_TEMPO ? PRACTICE_LISTEN : PRACTICE_WAIT;
		piece_begin();
		break;
	case 'r':
		piece_hands = piece_hands == PRACTICE_RIGHT ? PRACTICE_LEFT : piece_hands == PRACTICE_LEFT ? PRACTICE_BOTH : PRACTICE_RIGHT;
		piece_begin();
		break;
	case 'h':
		hints = !hints;
		if (!piece_ended)
			piece_ask();
		break;
	case 'k':
		key_names = !key_names;
		keyboard_names();
		break;
	case 'n':
		note_names = !note_names;
		tileSetVisible(1, note_names && !panel);
		break;
	case KEY_UP:
	case KEY_DOWN:
		if (c == KEY_UP && piece_scale < 100)
			piece_scale += 10;
		else if (c == KEY_DOWN && piece_scale > 50)
			piece_scale -= 10;
		practice_speed(&coach, piece_scale);
		piece_state();
		break;
	case 13:
		piece_begin();
		break;
	default:
		if (!paused && c >= 'a' && c <= 'g')
			piece_letter((byte)(c >= 'c' ? c - 'c' : c - 'a' + 5));
	}
}

static void list_key(char c)
{
	if (c == 'q')                             /* (LIST_MAX stops short of it) */
		menu_show();
	else if (c >= 'a' && c < 'a' + list_count)
	{
		row_clear(28, T_PAPER);
		put(4, 28, "Loading ...", T_INK, T_PAPER);
		if (piece_load((byte)(c - 'a' + 1)))
			piece_show();
		else
			put(4, 28, "That piece cannot be read: the file is damaged    Q menu", T_MISSED, T_PAPER);
	}
}
