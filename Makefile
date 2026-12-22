# PORT is the F256K2's USB debug serial port (make upload).
PORT    ?= /dev/tty.usbserial
HOSTCC  ?= cc
PYTHON  ?= python3
OSCAR64 ?= third_party/oscar64/bin/oscar64
F256LIB ?= third_party/f256lib-oscar64/f256lib
HOSTFLAGS := -std=c99 -Wall -Wextra -pedantic -Werror -O2

CORE    := src/midi_parse.c src/clock.c src/drill.c
HEADERS := src/midi_parse.h src/clock.h src/drill.h
TESTS   := midi_parse clock drill
PGZ     := build/coach.pgz
SD      := build/sd

.PHONY: gfx deps toolchain check test f256k package upload clean

# The compiler and the hardware library: git submodules under third_party/.
deps:
	scripts/deps.sh

toolchain: deps
	$(MAKE) -C third_party/oscar64/make compiler

# The pictures (notes, clefs) as C tables, rendered from the Bravura music font.  The
# result is kept in the repository: only needed after changing tools/make_gfx.py.
gfx: .venv
	@mkdir -p build
	.venv/bin/python tools/make_gfx.py src/gen_gfx.h --png build/gfx.png

.venv: requirements.txt
	python3 -m venv .venv
	.venv/bin/python -m pip install -r requirements.txt
	touch .venv

# Host-compiler pass over the portable core: every warning is an error.
check:
	$(HOSTCC) $(HOSTFLAGS) -fsyntax-only $(CORE)

# The core's rules, run on the host.
test: $(TESTS:%=build/%_test)
	@for t in $(TESTS); do build/$${t}_test || exit 1; done

build/%_test: tests/%_test.c src/%.c src/%.h tests/check.h
	@mkdir -p build
	$(HOSTCC) $(HOSTFLAGS) -o $@ $< src/$*.c

# The program, and what goes on the SD card ($(SD)/: copy it to the card, start "/- coach.pgz").
f256k: $(SD)/coach.pgz
$(SD)/coach.pgz: $(PGZ)
	@mkdir -p $(SD)
	cp $(PGZ) $@

$(PGZ): src/f256k_main.c src/gen_gfx.h $(CORE) $(HEADERS) tools/pgz_split.py
	@mkdir -p build
	$(OSCAR64) -tm=f256k -n -i=$(F256LIB) -o=build/coach.raw.pgz $<
	$(PYTHON) tools/pgz_split.py build/coach.raw.pgz $@

# build/sd as a zip named after the tag or the commit.
package: f256k
	cd $(SD) && zip -q -r ../piano-coach-$$(git describe --tags --always --dirty 2>/dev/null || echo dev).zip .

# Over the USB debug port.
upload: $(PGZ)
	$(PYTHON) third_party/FoenixMgr/FoenixMgr/fnxmgr.py --port $(PORT) --run-pgz $(PGZ)

clean:
	rm -rf build
