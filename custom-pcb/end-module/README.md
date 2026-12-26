# Chain end module

A small board that plugs onto the free end of a chain of
[dowjames v5.1](../dowjames-v5.1/) boards. It is where 5 V power and the I2C
lines enter the chain, and it carries the parts that otherwise get soldered to
the back of the first board.

**Status: version 1, not built.** No board has been made or powered. The files
pass the checks listed below, but the design has not been through a KiCad
design-rule check.

**It may not fit your enclosure.** The board lies flat beyond the last board of
the chain and makes the row about 42 mm longer at that end. Nobody has checked
that against any enclosure. See [Check the fit first](#check-the-fit-first).

![Face A](images/end-module-front.png) ![Face B](images/end-module-back.png)

## What is on it

| Part | Value                                                                    | Purpose                                                  |
| ---- | ------------------------------------------------------------------------ | -------------------------------------------------------- |
| J1   | 4-pin right-angle socket or pin header, 2.54 mm                          | Plugs onto the chain: GND, 5 V, SCL, SDA                 |
| R1   | 4.7k, 1/4 W axial                                                        | SCL pull-up to 5 V                                       |
| R2   | 4.7k, 1/4 W axial                                                        | SDA pull-up to 5 V                                       |
| C1   | 470 uF or more, 10 V or higher, radial, 5 mm lead spacing, up to 10 mm Ø | Holds the 5 V rail up when the motors start              |
| F1   | Resettable fuse, 5.08 mm lead spacing, or a wire link                    | Protects the chain's wiring                              |
| J2   | 2-pin 5.08 mm screw terminal, or 18 AWG wire soldered in                 | 5 V supply in                                            |
| J3   | 4 pads at 2.54 mm: GND, 5 V, SCL, SDA                                    | To the 5 V side of the level shifter, and 5 V to the ESP32 |

Power flows from J2 through F1 to the chain. C1, the pull-ups and J3's 5 V pad
are all on the fused side.

SDA and SCL on this board are 5 V signals, because the v5.1 board runs its
PCF8575 on 5 V. Do not wire J3's SCL and SDA straight to an ESP32. Put an I2C
level shifter between them, with its 5 V side toward this board.

## One board, two ways up

A chain has two different ends. One ends in pins (PREV) and the other in a
socket (NEXT), and they are mirror images. The same board serves both: use it
one way up for one end and turned over for the other.

| Chain end is | Face up | Fit at J1                                         |
| ------------ | ------- | ------------------------------------------------- |
| Pins (PREV)  | A       | Right-angle **socket** in the inner column        |
| Socket (NEXT)| B       | Right-angle **pin header** in the outer column    |

- Each face has a bracket around the column it uses and a line saying what to
  fit.
- Mount the connector on the face that is up, with its opening or pins toward
  the "TO CHAIN" edge. Mount the other parts on the same face.
- This assumes the v5.1 board carries its own chain connectors on its front
  face, as photos of built boards show. The face matters: with the board the
  wrong way up the pin order is reversed, which puts 5 V on the data lines.
  Check GND to GND with a meter before powering a chain.
- R1's holes are 7.62 mm apart, the closest a standard 1/4 W resistor lies
  flat. Bend its leads right at the body, or stand it on end.
- The two columns sit 9.65 mm and 4.5 mm from the edge, the same distances the
  v5.1 board uses for its own socket and header, so the module meets the chain
  the way two v5.1 boards meet each other.
- The labels are the same on both faces. C1's positive pad is the square one,
  marked "+".

The v5.1 board uses LCSC parts C2897386 (socket) and C32713263 (pin header).
Any 1x4 right-angle 2.54 mm parts of the same kind should fit.

## Ordering

This is a bare board that you solder by hand. There is no parts list or
placement file to upload.

1. Upload `end-module-gerbers.zip` to a board house such as JLCPCB.
2. Two layers, 1.6 mm thick, 1 oz copper. Leave the other options at their
   defaults.
3. Do not turn on assembly.

The board is 41 x 30 mm. A display with two chains needs two boards, one used
each way up if the chains are fed from opposite ends.

Before paying, compare the board house's own preview with the two images
above. They should match.

## Check the fit first

Nobody has checked where this board sits in an enclosure.

- **Length:** the board is 41 mm long and butts against the last v5.1 board, so
  it reaches about 42 mm past that board's edge.
- **Height:** with the connector rows lined up, the board stays inside the
  35 mm height of the v5.1 board (4.4 mm short of its top edge and 0.6 mm short
  of its bottom edge).
- **Thickness:** the tallest part is F1. A 2.5 A resettable fuse stands up to
  18.3 mm above the board (Bourns MF-R250 datasheet). C1 and the screw terminal
  are 10 to 13 mm. With a wire link in place of F1, about 13 mm is the most.

`fit-dummy.scad` (and `fit-dummy.stl`) is a printable model of the board with
blocks for its tallest parts, joined to a plain 35 x 35 mm plate standing in
for the last v5.1 board. Print it and try it at the end of a chain before
ordering. The gap between the two boards is set to 1 mm in the file; measure
yours and change it.

![Fit model](images/fit-dummy.png)

If it does not fit at the chain end, the board also works mounted somewhere
else on its two M3 holes. Leave J1 empty and run four wires from its pads to
the chain: 20 AWG or heavier for GND and 5 V, anything for SCL and SDA. Keep
them as short as the enclosure allows.

## What this board does not do

- It is only for chains of v5.1 boards.
- It does not shift levels. The level shifter is a separate part.
- It does not separate two chains that sit next to each other in one row. The
  boards on either side of that join still plug into each other, and their SCL
  and SDA pins there have to be kept apart some other way.
- F1 protects wiring. It is not sized from a measured motor current. A chain
  of five is estimated at under 1 A running and under 2 A at power-on, so a
  2.5 A hold part is a reasonable start; measure before settling on a value.

## How it was checked

`generate.py` is the design source. It holds the board as data, checks it and
writes every file here. It needs only Python 3.9 or newer.

```
python3 generate.py
```

Its checks: every net is one connected piece, different nets stay at least
0.35 mm apart, copper stays 0.5 mm from the edge, rings are at least 0.3 mm,
and the chain connector has the v5.1 pin order and pitch.

`verify.py` then reads the finished zip with a separate Gerber reader
([gerbonara](https://gerbonara.gitlab.io/gerbonara/)), works out which pads
the copper joins, and compares that with a hand-written table of the intended
wiring. It also confirms the layers and drill files are recognized, every hole
has a pad and a mask opening on both sides, and the outline is closed.

Last, it reads the v5.1 board's own manufacturing files from
`../dowjames-v5.1/` and compares the two chain connectors with this board's:
the same pin order from the top, the same 2.54 mm pitch, the same distance
from the edge, and rows that leave this board inside the v5.1 board's height.

```
python3 -m venv /tmp/v && /tmp/v/bin/pip install gerbonara
/tmp/v/bin/python verify.py
```

Smallest values in version 1: 0.54 mm between nets, 0.35 mm ring, 2.5 mm from
copper to the edge.

What these checks do not cover: part body sizes and hole sizes against real
parts (they follow typical datasheet values), and anything about the
enclosure.

## Files

| File                     | What it is                                      |
| ------------------------ | ----------------------------------------------- |
| `end-module-gerbers.zip` | Upload this to the board house                  |
| `gerber/`                | The same files, unzipped                        |
| `images/`                | Previews of both faces and of the fit model     |
| `fit-dummy.scad`, `.stl` | Printable model for checking the fit            |
| `generate.py`            | Design source and checks                        |
| `verify.py`              | Independent check of the manufacturing files    |
