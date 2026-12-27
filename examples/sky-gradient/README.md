# The sky gradient, to take away

*Here's one for obviousdisaster, who is "pinching the background gradient for future use though 😄". Pinch away!*

The sunset behind the title of the port, on its own: a generator for your own colours, ready-made copper lists, and a small
program that shows one. There is nothing of the game in this folder. Use it in your own game.

![left: 12 bits, plain rounding; middle: 12 bits as made here; right: 24 bits, AGA](sky.png)

*Left: 12-bit colours, plainly rounded. Middle: what the A500 shows here. Right: the 24-bit sky of the A1200.*

| File | What it is |
|---|---|
| `gradient.py` | makes everything below from a few colours; plain Python 3 (Pillow only for the picture) |
| `sky.i`, `sky_aga.i` | finished copper lists for assemblers, 12 and 24 bits |
| `sky.h` | both lists as C arrays, and the colour of each line |
| `sky.s` | complete example: takes over the machine, fades the sky in, leaves at a mouse click |
| `mkdisk.py` | puts `sky.s` on a boot disk, `sky.adf`, with the GNU assembler |

## How it works

**1. No bitplanes.** The sky is colour 0, the background. The copper gives it a new value at the start of every line, so it costs no
memory for pictures, no blitter and no processor time, and it fills the borders as well. Whatever you draw with colour 0 is see-through to it.

    dc.w  $2c07,$fffe      ; wait: line $2c, far left, before anything can be seen
    dc.w  $0180,$0002      ; COLOR00
    dc.w  $3807,$fffe
    dc.w  $0180,$0103

A line whose colour is the same as the one before gets no entry. The whole sky is about 1.3 KB of chip memory, about 5 KB for AGA.

**2. A few key colours, straight lines between them.** This is the whole sunset (line:colour, for a picture of 236 lines):

    A500    0:002 40:103 100:317 150:639 185:b4a 205:f85 211:fb6 | 212:628 218:215 235:102
    A1200   0:02030f 45:0d0a35 100:35166b 145:73309a 178:b9488f 198:f07a5a 211:ffc266 | 212:7c3a80 218:3a1f66 235:0c0a30

What makes it look like an evening: more than half of it is nearly dark; the keys move closer together towards the horizon, so the colour
changes fastest there; it goes through purple and pink instead of straight from blue to orange, which would turn grey in the
middle; and at line 212 it jumps back to dark purple. That hard edge is the horizon.

**3. Rounding errors are handed on.** The A500 has 16 steps each of red, green and blue, so a plain gradient falls into broad bands. Here
half of what rounding takes away from a line is added to the next one. Where a colour lies between two steps, the lines
alternate, and the bands dissolve. The three parts do this separately and so seldom step on the same line.

```python
err = [0, 0, 0]
for y in range(lines):
    for i, v in enumerate(exact_colour(y)):          # 0.0 to 15.0
        want = v + err[i] * .5
        n = max(0, min(15, round(want)))             # what the A500 gets
        err[i] = want - n                            # what the next line has to make up for
```

**4. AGA: 24 bits in two halves.** The upper four bits of each part are written first; then the lower four, to the same register, with LOCT
(bit 9 of BPLCON3) set. That is smooth enough without step 3.

    dc.w  $0106,$0c00, $0180,$0123     ; the colour $1a2b3c: upper halves 1, 2, 3
    dc.w  $0106,$0e00, $0180,$0abc     ; lower halves a, b, c

**5. The line after 255.** The copper counts lines in eight bits. Before the first wait beyond line 255 comes `$ffdf,$fffe`, the
end of line 255; after it, counting starts again at 0. `gradient.py` puts it in.

## Your own sky

    python3 gradient.py                                                        # the sunset, 256 lines
    python3 gradient.py --keys "0:013 120:27a 200:8ce 255:eff" --out day       # a clear day
    python3 gradient.py --keys "0:000 128:012 255:134" --lines 200 --top 0x40  # other size and place

* Keys may have three or six hex digits. They are stretched to `--lines`.
* `--reg 0x18c` puts the gradient into colour 6 instead: that is how the gold of the logo on the title is made.
* `--carry 0` gives plain rounding, `--carry 1` hands on the whole error (rougher), `.5` is what the title uses.
* `--bplcon3`: on AGA, the value your own screen uses there. The list writes that register, so it has to know.

In a game:

* **Merge the lists.** There is only one copper list. The waits must stay in order from top to bottom, so your own (sprites, splits,
  a score panel) go in between. On a line with both, put your moves behind the same wait. In Python, `soft12()` returns the
  colours line by line, and you can build one list from it, as [`tools/mkgfx.py`](../../tools/mkgfx.py) does.
* **Mind the time on a line.** The wait is at the far left, and there is room for some ten moves before the picture begins, fewer
  with many bitplanes or on AGA, where the sky alone takes four.
* **Chip memory.** The list has to lie there. In C, copy the array to chip memory or put it into a chip section.
* **Two playfields:** colour 0 lies behind both, so clouds or hills can scroll in front of the sky. The A500 title has its clouds in sprites.
* **Fading:** `fade` in `sky.s` multiplies every colour by 0 to 16 sixteenths and writes it into the list. The list never changes its length.

In C, with your own list in chip memory:

```c
#include "sky.h"
static unsigned short *put_sky(unsigned short *cop)     /* cop: where the list goes on; returns its new end */
{
    unsigned short i;
    for (i = 0; i < sizeof sky_copper / sizeof *sky_copper; i++) *cop++ = sky_copper[i];
    return cop;                                         /* more of your own, then 0xffff, 0xfffe */
}
```

## Trying the example

    python3 gradient.py && python3 mkdisk.py            # sky.adf, any Amiga; "mkdisk.py aga" makes sky_aga.adf
    vasmm68k_mot -Fhunkexe -o sky sky.s                 # or as a program for the CLI

Tested in an emulator from the boot disk: A500 with Kickstart 1.3, and the AGA one on an A1200 with 3.1. The vasm line and leaving to a running
Workbench are not tested. From the disk, a click ends it and hands back to the system, which has nothing further to start.

## Where it is in the port

* Title, A500: `sky`, `level()` and the loop after them in [`tools/mkgfx.py`](../../tools/mkgfx.py).
* Title, A1200: `SKY` and the copper list in [`tools/mkaga.py`](../../tools/mkaga.py).
* In the levels it works differently: the ground is a real picture there, so *all* its colours are multiplied, from about 0.7 at the top to 1.25 at the
  bottom, at 54 heights, one every four lines. Those tables are at the top of `tools/mkgfx.py`, and [`amiga/enhance.c`](../../amiga/enhance.c) builds the list.
