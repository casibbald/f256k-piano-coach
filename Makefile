# PORT is the F256K2's USB debug serial port (make upload).
PORT    ?= /dev/tty.usbserial
HOSTCC  ?= cc
PYTHON  ?= python3
OSCAR64 ?= third_party/oscar64/bin/oscar64
F256LIB ?= third_party/f256lib-oscar64/f256lib
HOSTFLAGS := -std=c99 -Wall -Wextra -pedantic -Werror -O2

CORE    := src/midi_parse.c src/clock.c src/drill.c src/practice.c
HEADERS := src/midi_parse.h src/clock.h src/drill.h src/practice.h
TESTS   := midi_parse clock drill practice
PGZ     := build/coach.pgz
SD      := build/sd/coach
PIECES  := $(patsubst songs/%.notes,$(SD)/%.pcs,$(wildcard songs/*.notes))
# The Python that draws (it needs Pillow): the repo's own environment, made when missing.
DRAW_PY ?= .venv/bin/python
DRAW_ENV := $(if $(filter .venv/%,$(DRAW_PY)),.venv)

.PHONY: gfx deps toolchain check test f256k package upload clean

# The compiler and the hardware library: git submodules under third_party/.
deps:
	scripts/deps.sh

toolchain: deps
	$(MAKE) -C third_party/oscar64/make compiler

# The pictures (notes, clefs), rendered from the Bravura music font: gen_gfx.h and gen_gfx.bin.  The
# result is kept in the repository: only needed after changing tools/make_gfx.py.
gfx: $(DRAW_ENV)
	@mkdir -p build
	$(DRAW_PY) tools/make_gfx.py src/gen_gfx.h --png build/gfx.png

.venv: requirements.txt
	python3 -m venv .venv
	.venv/bin/python -m pip install -r requirements.txt
	touch .venv

# Host-compiler pass over the portable core: every warning is an error.
check:
	$(HOSTCC) $(HOSTFLAGS) -fsyntax-only $(CORE)

# The core's rules, run on the host.
test: $(TESTS:%=build/%_test) $(DRAW_ENV)
	@for t in $(TESTS); do build/$${t}_test || exit 1; done
	$(DRAW_PY) tests/convert_test.py

build/%_test: tests/%_test.c src/%.c src/%.h tests/check.h
	@mkdir -p build
	$(HOSTCC) $(HOSTFLAGS) -o $@ $< $(filter-out %_test.c,$(filter %.c,$^))

build/practice_test: src/clock.c src/clock.h

# The program, and what goes on the SD card (copy the folder $(SD), start "/- coach/coach.pgz").
f256k: $(SD)/coach.pgz $(PIECES)
$(SD)/coach.pgz: $(PGZ)
	@mkdir -p $(SD)
	cp $(PGZ) $@

# A piece: checked, engraved and packed by the converter.
$(SD)/%.pcs: songs/%.notes tools/convert.py tools/make_gfx.py | $(DRAW_ENV)
	$(DRAW_PY) tools/convert.py $< $@

$(PGZ): src/f256k_main.c src/f256k_piece.c src/gen_gfx.h src/gen_gfx.bin $(CORE) $(HEADERS) tools/pgz_split.py
	@mkdir -p build
	$(OSCAR64) -tm=f256k -n -i=$(F256LIB) -o=build/coach.raw.pgz $<
	$(PYTHON) tools/pgz_split.py build/coach.raw.pgz $@ 0x070000 src/gen_gfx.bin     # GFX_FAR

# The program with a README as build/piano-coach-<tag or commit>.zip, for anyone to try.
package: f256k
	$(PYTHON) tools/make_package.py $(SD)/coach.pgz $(PIECES)

# Over the USB debug port.
upload: $(PGZ)
	$(PYTHON) third_party/FoenixMgr/FoenixMgr/fnxmgr.py --port $(PORT) --run-pgz $(PGZ)

clean:
	rm -rf build
