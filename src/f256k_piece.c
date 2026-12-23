/* A piece on the screen: the keyboard on top, the notation under it moving right to left
 * past a lit band.  Part of f256k_main.c.  The notation is a strip of 16 x 16 tiles that
 * tools/convert.py drew; here it is only scrolled.  The rules are practice.c's. */

#define PIECE_FILE      "ode.pcs"
#define PIECE_TILES     0x030000ul        /* four sets of 256 tiles */
#define PIECE_MAP       0x024000ul        /* the notation */
#define PIECE_NAMES     0x02a000ul        /* the letters under the notes */
#define PIECE_COLUMNS   819
#define PIECE_BAND      0x023000ul        /* one 16 x 16 sprite in the band's colour */
#define PIECE_LOOP      0x023400ul        /* one 32 x 32 sprite: a line at its left edge */
#define PIECE_MAX       600
#define PIECE_ROWS      15

#define PIECE_TREBLE_Y  114               /* the staves' bottom lines, as in convert.py */
#define PIECE_BASS_Y    194
#define PLAYHEAD_X      100
#define CLEF_BOX_W      50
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

#define ROW_ASK         6
#define ROW_KEYS        27                /* and the one after */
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
	uint16_t end, bar, n_events, columns, n_tiles, lead;
	char     title[32], composer[32];
};

static struct piece_head  piece;
static struct piece_event piece_events[PIECE_MAX];
static struct practice    coach;
static byte piece_loaded, piece_mode = PRACTICE_WAIT, piece_hands = PRACTICE_RIGHT, piece_scale = 100;
static byte key_shown[N_KEYS], good_key, good_frames, bad_key, bad_frames;
static byte key_names = 1, note_names = 1;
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

static byte piece_load(void)
{
	uint8_t *fd;
	byte ok = 0;

	if (piece_loaded)
		return 1;
	fd = fileOpen(PIECE_FILE, "r");
	if (!fd)
		return 0;
	if (fileRead(&piece, 1, sizeof(piece), fd) == (int16_t)sizeof(piece) && piece.magic[0] == 'P' && piece.magic[1] == 'C'
	    && piece.magic[2] == 'S' && piece.magic[3] == '2' && piece.n_events <= PIECE_MAX && piece.n_tiles <= 1024 && piece.columns <= PIECE_COLUMNS
	    && piece_read(fd, (byte *)piece_events, piece.n_events * sizeof(struct piece_event)))
		ok = piece_read_far(fd, PIECE_MAP, (uint32_t)piece.columns * (PIECE_ROWS * 2))
		     && piece_read_far(fd, PIECE_NAMES, (uint32_t)piece.columns * (PIECE_ROWS * 2))
		     && piece_read_far(fd, PIECE_TILES, (uint32_t)piece.n_tiles << 8);
	fileClose(fd);
	piece_loaded = ok;
	return ok;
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
static void piece_state(void)
{
	byte col;

	row_clear(ROW_STATE, T_BAR);
	put(1, ROW_STATE, piece_mode == PRACTICE_WAIT ? "WAIT" : "LISTEN", T_BAR_INK, T_BAR);
	put(9, ROW_STATE, piece_mode == PRACTICE_LISTEN ? "" : piece_hands == PRACTICE_BOTH ? "both hands"
	    : piece_hands == PRACTICE_RIGHT ? "right hand" : "left hand", T_BAR_INK, T_BAR);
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
	if (piece_mode == PRACTICE_WAIT)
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
	if (piece_metronome && coach.beat)
	{
		put(60, ROW_ASK, "beat ", T_DIM, T_CLEAR);
		put_number(65, ROW_ASK, coach.beat, T_INK, T_CLEAR);
	}
}

/* The line under the keyboard: with hints on the names of the notes to play, then how
 * the loop is getting on. */
static void piece_ask(void)
{
	byte i, col;

	asked_stale = 0;
	row_clear(ROW_ASK, T_CLEAR);
	if (paused)
		put(70, ROW_ASK, "PAUSED", T_MISSED, T_CLEAR);
	beat_show();
	if (loop_state == LOOP_MARKED)
		put(24, ROW_ASK, "Go to the last bar, then press L", T_MISSED, T_CLEAR);
	else if (loop_state == LOOP_ON && coach.passes)
	{
		col = put(24, ROW_ASK, "Round ", T_DIM, T_CLEAR);
		col = put_number(col, ROW_ASK, coach.passes + 1, T_DIM, T_CLEAR);
		if (piece_mode == PRACTICE_WAIT)
		{
			col = put(col, ROW_ASK, ".  Last round ", T_DIM, T_CLEAR);
			col = put_number(col, ROW_ASK, coach.last, coach.last >= 90 ? T_RIGHT : T_MISSED, T_CLEAR);
			put(col, ROW_ASK, "% right", T_DIM, T_CLEAR);
		}
	}
	col = 7;
	if (!hints || piece_mode != PRACTICE_WAIT || !coach.left)
		return;
	put(1, ROW_ASK, "Play", T_INK, T_CLEAR);
	for (i = 0; i < coach.n_want; i++)
		if (!coach.want_done[i])
		{
			textSetCharAndAttrAt(col, ROW_ASK, letter_names[drill_letter(coach.want_pitch[i])], (byte)((T_HINT_INK << 4) | T_HINT));
			if (key_is_black((byte)(coach.want_pitch[i] - FIRST_KEY)))
				textSetCharAndAttrAt(++col, ROW_ASK, '#', (byte)((T_HINT_INK << 4) | T_HINT));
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
			    - (int32_t)(coach.clock.tick * piece.ppx / piece.ppq)) + PLAYHEAD_X - 15;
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

static void piece_scroll(void)
{
	uint16_t x = (uint16_t)(piece.lead - PLAYHEAD_X + coach.clock.tick * piece.ppx / piece.ppq);

	tileSetScroll(0, (byte)(x & 15), x >> 4, 0, 0);
	tileSetScroll(1, (byte)(x & 15), x >> 4, 0, 0);
	loop_marks();
}

static void piece_begin(void)
{
	practice_silence(&coach);
	coach_sounds();
	practice_start(&coach, piece_events, piece.n_events, piece.end, piece.bar, piece.ppq, piece.tempo, piece_mode, piece_hands);
	coach.any_octave = any_octave;
	clock_set_scale(&coach.clock, piece_scale);
	coach.metronome = piece_metronome;
	if (loop_state == LOOP_ON)
		practice_range(&coach, (uint16_t)((loop_first - 1) * piece.bar), (uint16_t)(loop_last * piece.bar), 1);
	else
		practice_range(&coach, 0, piece.end, 0);
	paused = piece_ended = good_frames = bad_frames = shown_passes = 0;
	bad_key = 255;
	shown_bar = bar_now();
	piece_scroll();
	row_clear(ROW_KEYS, T_CLEAR);
	put(1, ROW_KEYS, "SPACE pause  RETURN restart  W wait/listen  R hands  ARROWS bar, speed  Q menu", T_DIM, T_CLEAR);
	row_clear(ROW_KEYS + 1, T_CLEAR);
	put(1, ROW_KEYS + 1, "L loop  M metronome    show:  H hint  K key names  N note names", T_DIM, T_CLEAR);
	piece_state();
	piece_ask();
}

static void piece_show(void)
{
	byte i;

	notes_hide();
	title(0);
	put(16, ROW_TITLE, "            ", T_BAR_INK, T_BAR);
	put(16, ROW_TITLE, piece.title, T_BAR_INK, T_BAR);
	put(44, ROW_TITLE, piece.composer, T_BAR_INK, T_BAR);
	rows_clear(1, 28, T_CLEAR);

	graphicsDefineColor(CLUT_INK, G_BAND, 0xff, 0xdc, 0x90);
	graphicsDefineColor(CLUT_INK, G_BLACK, 0x20, 0x20, 0x28);
	graphicsDefineColor(CLUT_INK, G_LOOP, 0x20, 0xa0, 0x40);
	graphicsDefineColor(CLUT_INK, G_NAME_RIGHT, 0x10, 0x58, 0xc8);
	graphicsDefineColor(CLUT_INK, G_NAME_LEFT, 0xb8, 0x58, 0x00);
	fill(0, 0, SCREEN_W, 240, 0);
	keyboard_draw();
	fill(0, KEYS_Y + KEYS_H + 2, CLEF_BOX_W, 174, G_PAPER);        /* the clefs stay; the notes go by behind them */
	for (i = 0; i < 5; i++)
	{
		fill(STAFF_LEFT, PIECE_TREBLE_Y - i * GFX_UNIT, CLEF_BOX_W - STAFF_LEFT, 1, G_STAFF);
		fill(STAFF_LEFT, PIECE_BASS_Y - i * GFX_UNIT, CLEF_BOX_W - STAFF_LEFT, 1, G_STAFF);
	}
	stamp(GFX_TREBLE, GFX_TREBLE_W, GFX_TREBLE_H, CLEF_X, PIECE_TREBLE_Y - 4 * GFX_UNIT - GFX_TREBLE_TOP);
	stamp(GFX_BASS, GFX_BASS_W, GFX_BASS_H, CLEF_X, PIECE_BASS_Y - 4 * GFX_UNIT - GFX_BASS_TOP);
	fill(STAFF_LEFT, PIECE_TREBLE_Y - 4 * GFX_UNIT, 1, PIECE_BASS_Y - PIECE_TREBLE_Y + 4 * GFX_UNIT + 1, G_STAFF);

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
		spriteSetPosition(SPR_BAND(i), PLAYHEAD_X - 8 + 32, (uint16_t)(58 + i * 16 + 32));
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
	for (i = 0; i < N_LOOP; i++)
		spriteSetVisible(SPR_LOOP(i), false);
	POKE(VKY_MSTR_CTRL_0, VIDEO_MODE);
	POKE(VKY_LAYER_CTRL_0, 0x10);
	POKE(VKY_LAYER_CTRL_1, 0x02);
	draw_staff();
	menu_show();
}

static void piece_frame(void)
{
	uint16_t bar;
	byte col;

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
		row_clear(ROW_ASK, T_CLEAR);
		if (piece_mode == PRACTICE_WAIT)
		{
			col = put(1, ROW_ASK, "Well played: ", T_RIGHT, T_CLEAR);
			col = put_number(col, ROW_ASK, practice_accuracy(&coach), T_RIGHT, T_CLEAR);
			put(col, ROW_ASK, "% right.  RETURN to play it again", T_RIGHT, T_CLEAR);
		}
		else
			put(1, ROW_ASK, "The end.  W to play it yourself, RETURN to hear it again", T_RIGHT, T_CLEAR);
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
		paused = !paused;
		if (paused)
		{
			practice_silence(&coach);
			coach_sounds();
		}
		if (!piece_ended)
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
		coach_sounds();
		if (!coach.done)
			piece_ended = 0;
		piece_state();
		if (!piece_ended)
			piece_ask();
		break;
	case 'w':
		piece_mode = piece_mode == PRACTICE_WAIT ? PRACTICE_LISTEN : PRACTICE_WAIT;
		piece_begin();
		break;
	case 'r':
		piece_hands = piece_hands == PRACTICE_RIGHT ? PRACTICE_LEFT : piece_hands == PRACTICE_LEFT ? PRACTICE_BOTH : PRACTICE_RIGHT;
		piece_begin();
		break;
	case 'h':
		hints = !hints;
		piece_ask();
		break;
	case 'k':
		key_names = !key_names;
		keyboard_names();
		break;
	case 'n':
		note_names = !note_names;
		tileSetVisible(1, note_names);
		break;
	case KEY_UP:
	case KEY_DOWN:
		if (c == KEY_UP && piece_scale < 100)
			piece_scale += 10;
		else if (c == KEY_DOWN && piece_scale > 50)
			piece_scale -= 10;
		clock_set_scale(&coach.clock, piece_scale);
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
