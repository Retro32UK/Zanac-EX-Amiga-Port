# Needs: python3 with numpy and Pillow, gcc, gcc-m68k-linux-gnu, binutils-m68k-linux-gnu, git, fonts-dejavu-core
# listing/src: the sources of github.com/antxiko/ZanacEx-disassembly
all: build/zanacex.o

build/zanacex.s: tools/z80to68k.py tools/translate.py
	mkdir -p build
	python3 tools/translate.py listing $@
build/zanacex.o: build/zanacex.s runtime/runtime.s runtime/macros.i
	m68k-linux-gnu-as -m68000 -I runtime -o $@ $<
	m68k-linux-gnu-as -m68000 -I runtime -o build/runtime.o runtime/runtime.s
build/harness.so: tests/harness.c tests/play.c tests/build_harness.sh
	sh tests/build_harness.sh

# run with make -j4 test
G = game0 game1 game2 game3
O = ops6 ops1
P = play1 play2 play3 play4
# whole game, only with zanacex.rom
ifneq ($(wildcard zanacex.rom),)
PLAY = $(P)
endif
test: $(G) $(O) $(PLAY)
	python3 tests/coverage.py
	python3 tests/frame_cost.py | tail -1
$(G): game%: build/harness.so
	python3 tests/test_game.py 1 1500 $*/4
$(O): ops%: build/harness.so
	python3 tests/test_ops.py 1 700 $*
$(P): play%: build/harness.so
	sh tests/play_group.sh $*
.PHONY: all test $(P) $(G) $(O)

.PHONY: disk adf amigatest
# from your own zanacex.rom to build/zanac.adf: fetches the listing, takes the letters and sprites out of the ROM, builds
LISTING = 39396e8c97aea96c585d7cb13ad25b2460950085
disk: listing/src
	python3 tools/takeout.py
	$(MAKE) adf
	@echo; echo "Done: build/zanac.adf. It contains the game: for your own use, not for sharing."
listing/src:
	@test -f zanacex.rom || { echo "zanacex.rom is missing: put your own copy of the game here"; exit 1; }
	mkdir -p build listing
	test -d build/disassembly || git clone -q https://github.com/antxiko/ZanacEx-disassembly build/disassembly
	git -C build/disassembly checkout -q $(LISTING)
	cp -r build/disassembly/src listing/src
adf:
	mkdir -p build
	python3 tools/mkadf.py
amigatest: adf
	sh tests/build_harness.sh
	printf '%s\n' 1 2 3 4 5 6 7 8 9 10 | xargs -P4 -I@ python3 tests/amiga.py 4@ 5000 @
