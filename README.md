# Zanac-EX-Amiga-Port
Low effort Claude code port of this classic MSX game (with some of our own improvements)

A port of Zanac EX (MSX2, Compile / Pony Canyon, 1986) to the PAL Amiga: A500 with 1 MB up to A1200 with 68060, one bootable disk for
all of them. The game's own Z80 code is translated to 68000; picture and sound are native. By Karl @ Retro32, who is not a real Amiga
developer. Support proper Amiga developers: buy their games.

## This is source code only
The game belongs to its rights holders. The ROM, its disassembly, everything made from them and the finished disk are **not** in this repository.
But if you own the game, one command makes the disk from your own copy of the ROM.

## Building the disk
On Linux (Debian or Ubuntu; on Windows inside WSL):

    sudo apt install git make gcc gcc-m68k-linux-gnu binutils-m68k-linux-gnu python3-numpy python3-pil fonts-dejavu-core
    git clone https://github.com/Retro32UK/Zanac-EX-Amiga-Port
    cd Zanac-EX-Amiga-Port
    cp /path/to/your/dump zanacex.rom
    make disk

`zanacex.rom` is your own dump of the 128 KB cartridge, sha1 `23e702084e3031158a50a0560746767bbc1b7bee`; anything else is refused.
After less than a minute there is `build/zanac.adf`, for an emulator or a real floppy. It contains the game, so keep it to yourself.

What `make disk` does:

1. fetches the commented listing from [antxiko/ZanacEx-disassembly](https://github.com/antxiko/ZanacEx-disassembly) into `listing/src`, without which this port would not exist;
2. `tools/takeout.py` takes the lettering and the 511 sprite shapes out of your ROM. The repository only says where they are (`tools/shapes.txt`);
3. `tools/mkadf.py` translates, draws, composes and packs everything.

Third-party code used by the tests: [Musashi](tests/third_party/musashi) (68000) and [z80](tests/third_party/z80), each under its own licence.

## How it works

`tools/z80to68k.py` turns the commented Z80 listing of the MSX2 game into 68000 assembly. `tools/translate.py` holds
what is special to this game: the 30 places replaced by hand (table jumps, text after calls, bank calls, interrupt).

    make            translate and assemble (build/zanacex.s, .o)
    make -j4 test   compare the result with a Z80 emulator

`make adf` builds the bootable disk, see "The Amiga disk".

## Tests
* `test_ops.py`: each distinct instruction form, then random programs, on a Z80 core and a 68000 core.
* `test_game.py`: the game's routines from random game states; compares registers, memory, and video/sound port writes.
  Without `zanacex.rom` (131,072 bytes, your own) in this folder, all data tables are random noise.
* `play.py` (needs the ROM): the whole game from power-on, on both processors, with a simulated MSX2 video chip and a random
  player. RAM, video memory, video registers and sound writes must match after every frame. It can save pictures.
  Interrupts arrive only while the game waits for a frame, video commands take no time, and the sprite overflow flag is
  never set in `tests/play.py` (`tests/amiga.py` does set it in MSX mode). Lives are topped up so that runs get far.
* `coverage.py`: which instructions ran in matching runs. `frame_cost.py`: 68000 cycles for the object loop.

Known limits of the comparison:
* Flags are not compared after whole game routines, only their effects. Undefined flags are never compared.
* Where hand-written code leaves a different throwaway value in a register, the strict pass copies the 68000's value to
  the Z80 side (`exact` in harness.c). A second pass without that compares memory and ports only.
* Cycle counts leave out MSX wait states and Amiga memory contention.

## Private files
`listing/`, `build/` and `*.rom` contain the copyrighted game. Do not distribute them.

## The Amiga disk

`make adf` builds `build/zanac.adf`: a bootable PAL disk for an A500 with 1 MB (512 KB chip + 512 KB other memory).
`make disk` does that as well, after fetching what is missing. Needs your own `zanacex.rom`; the disk contains the game's data, so it is for your own use only.

Joystick in port 2. Fire skips the intro and does both jobs (shoot, special weapon), as SPACE does on the MSX.
The same disk detects the machine: Kickstart 1.3 to 3.1, A500 to A1200 / 68060.

- `amiga/native.c` video chip of the MSX2 on Amiga hardware, `amiga/music.c` sound, `amiga/glue.s`, `amiga/boot.s`
- `tools/mkmusic.py` synthesises the instruments and arranges the game's tunes (`mkmusic.py wav DIR` writes previews);
  `tools/tunedump.c` runs the game's own music code to get the notes
- `tools/mkintro.py` draws the first two screens; put a logo in `assets/retro32.png` and it replaces the lettering
- `tests/modes.py area [frames] [every] [seed]` puts the original and the four kinds of graphics side by side (`build/modes`) and
* `sh tests/build_soak.sh; python3 tests/soak.py area frames seed mode cpu [bullets]`: the AGA side alone with real timing. Blits take time, interrupts come in the middle of the work, and memory and stack are guarded. `F2=1` changes the graphics on the way, `MORTAL=1` lets the ship die.
* If the game fails on a real machine, `crash()` in `amiga/survive.c` shows a page of figures; PLACE is an address in `build/am0.elf`, so keep that file for each release.
* `tests/weapons.py out.png [area]` shows every special weapon enlarged, original above AGA+; `WPN=2,2,5` drops those weapon chips on the ship in `tests/modes.py`; `CHIPS=1` does so at random in `tests/shapes.py`, which collects the shapes to paint. `tests/warp.py`: the flash of the warp.
  checks that every sprite of the original is there and, on AGA, that the ground has the same colour numbers. `WPN=3` gives a special
  weapon, `STEP=1` checks every frame, `BH=1` turns the bullets on.
- `tests/amiga.py seed frames area` compares the disk's code with the original after every frame: memory, picture, and
  whether the soundtrack plays the right notes on time (`MUSIC=0` for the original sound). `make amigatest` does all areas.
- `tools/mkadf.py DEBUGBAR AREA=6` builds a disk that plays by itself and counts late frames in the status bar

V14 itself has run in emulators only, earlier versions also on a real A500 and an A1200 with 68060. Not tested: the ending. Areas 11 and 12 only by the picture comparison of the MSX mode.

## The sky gradient
*Here's one for obviousdisaster: "pinching the background gradient for future use though 😄"*

The sunset on the title uses no bitplanes. The copper gives colour 0 a new value on every line, between a few key colours:

![the key colours](examples/sky-gradient/colours.png)

| | Sky, from the top down | Below the horizon |
|---|---|---|
| A500 | `$002` `$103` `$317` `$639` `$b4a` `$f85` `$fb6` | `$628` `$215` `$102` |
| A1200 | `$02030f` `$0d0a35` `$35166b` `$73309a` `$b9488f` `$f07a5a` `$ffc266` | `$7c3a80` `$3a1f66` `$0c0a30` |

An A500 has only 16 steps of each of red, green and blue, so half of each line's rounding error is handed on to the next line. That breaks up the
bands. On AGA machines the copper writes 24-bit colours in two halves instead.

**[examples/sky-gradient](examples/sky-gradient)** has it ready for your own game: how it works in detail, a generator for any colours,
copper lists for assembler and C, and a complete example with a fade. Nothing of the game is in there, and that folder is under the MIT licence.

![the sky: plain 12 bits, 12 bits as done here, 24 bits](examples/sky-gradient/sky.png)

## Options
On the options screen (joystick) or at any time with the keys:
* F1 music: the original, the Amiga soundtrack, or metal (`tools/mkmetal.py`: all sounds synthesised, all riffs our own).
* F2 graphics: MSX or Amiga, on AGA machines with 2 MB also AGA, with real fast memory also AGA+. The Amiga side (`amiga/enhance.c`, tables from `tools/mkgfx.py`) has a colour gradient per area made
  by the copper, light and shade on sprites, a score panel, clouds and stars in the hardware sprites, shadows, sparks, a ship that
  leans and burns, and a title with a sunset and seven layers of stars and clouds. The extras pause while the game is behind.
  The drone (weapon 3) circles the ship at half the speed of the original here; with the MSX graphics it is as fast as it was.
  AGA (`amiga/aga.c`, pictures from `tools/mkaga.py`): painted backdrops, 24-bit colours, weather, glowing debris, a shine on the logo.
  Its moving things have a palette of their own of 16 more colours: `tools/mkart.py` paints every shape listed in `listing/shapes.bin` (made from the ROM by `tests/shapes.py`) with light, shade and a halo, and holds the five hand-drawn ships; the program finds a painting by what the original shape looks like. Explosions are animations of 48 x 48 and 32 x 32, their light on the ground is stamped by the blitter, and the instruments are a longer set (`build/samples2.bin`).
  AGA+ (`amiga/light.c`, needs fast memory, meant for a 68030 or better): light from explosions, engines and shots falls on the ground.
* F3 bullet hell (`amiga/bullets.c`): enemies fire up to 40 more bullets, 96 on an A1200, 144 in AGA+, drawn with multiplexed hardware sprites; always 40 in survival.
* For tests: Ctrl + I makes the ship invincible (it blinks for two seconds; again to switch it off), Ctrl + N warps to the next area; from area 12, to the ending. Off by default; a survival time made with it is not kept. Area 11 repeats, as in the original, until its last base is destroyed.
  Pressed again: survival (`amiga/survive.c`), bullet hell with one ship and a clock. It is the same on every machine: the clock
  counts steps of the game, not time. The five best times are kept on the disk (`amiga/disk.c`): the last cylinder holds
  the table twice, written in turn; nothing is written unless that cylinder already holds such a table. Every build starts with an
  empty table. In an emulator the ADF must be writable (FS-UAE: `writable_floppy_images=1`, otherwise it keeps an overlay file).
* M on the title: music player (`amiga/player.c`, `tools/mktape.py`): every tune in all three versions on a tape deck.
* D on the title: demo, a loop of pages and play. It previews AGA and AGA+ only where the machine has them; elsewhere the page says so. Fire or Esc ends it.
* S on the title: slop. Before the options comes a cracktro with a trainer (`amiga/cracktro.c`).
* P or F10 pauses, as in the original, which shows nothing; here a notice says PAUSED, and fire goes on as well.
* F5 help: what the modes do, what they need, credits (`tools/font8.py`). The game waits; fire turns the page, F5 or Esc leads back.
* On AGA machines drums and sound effects are mixed in software into one channel, so effects never silence the music. On the A500 effects still borrow the chord and drum channels.

`tests/amiga.py` with `GFX=0 MUSIC=0` compares with the original picture; `HELL=1` turns the bullets on: the run then ends with a
difference at C400 (the ship) when the first one hits. `HELL=2` is survival, which differs at once at C012 (no spare ships).

The C code is compiled with `-mstrict-align -fno-store-merging`: a 68000 stops at a word on an odd address, later processors do not.

## MSX mode
Same game state and same picture as the model of the MSX2 in `tests/msx.h` for every frame compared. That includes eight sprites a line,
the flicker the game makes of it, and the sprite that moves up a line when its position would be 0xD8. It is not cycle exact.

One thing is mended: in the original, the friendly craft that leaves over the top of the screen (a915) takes one address too many off
the stack, and the game may run wild. `tools/mkadf.py` turns that jump into a call. `tests/idle.py` found it (`FIX=1` mends the ROM too).

## Memory on a plain A1200
All 2 MB are in use. An AGA machine therefore takes a smaller chip block without the plain sounds (`CHIPAGA`, `ROOM2`). If the pictures
do not fit, `boot.s` gives it back and starts as on an A500. `tools/mkadf.py` stops if the three blocks together grow past 1,980,000 bytes.

## Speed
* The program, the AGA pictures and the sounds are packed on the disk (`tools/pack.c`, unpacked by `amiga/boot.s`): about 85 KB of the disk are free.
* What only runs on AGA machines is compiled for the 68020, what both need is there twice (`xxx__20`). `tools/mkadf.py` stops if
  code for the 68000 could get into 68020 code; add a function to `guarded` there only if it cannot be called on a 68000.
* AGA: blits wait in a queue that the interrupt of the blitter works off while the game goes on (`put()` in `amiga/aga.c`). A picture
  that is not ready in time is left out, the game does not wait. `bsync()` before anything else uses the blitter.
* The A500's loops for objects, for the ground behind them and for the light on shapes are in assembly (end of `amiga/glue.s`);
  only the rows of a shape that hold something are drawn.
* `HOT=render,bob` with `tests/amiga.py` lists the cycles of each instruction in the frames that take too long.
