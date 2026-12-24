# Atari: verification and testing findings

This is the log of how the fork's Atari core (`Core/Atari`) was checked, what the checks found, and
what is still open. The core is new in this fork, so there is no "before" version: the findings are
the errors found while it was written, and the deliberate differences from the reference emulator.

Snapshot: 2026-12-24, x86-64 Linux.

## Atari 2600

### Summary

| # | Area | Result | Status |
|---|---|---|---|
| A1 | 6502 (`Core/Shared/Processors/M6502`) | 2,560,000 of 2,560,000 SingleStepTests `6502` tests: registers, RAM and the bus access of every cycle, decimal mode and unofficial instructions included | **Clean** |
| A2 | TIA + RIOT | 1,300 random cartridges run 60 frames in MesenCE and in Stella: every pixel, the 128 bytes of RAM and every sound sample are compared | **Clean** (exceptions explained below) |
| A3 | Bank switching | 47 variants (size, RAM) of 33 cartridge types, plus DPC, FE and the Supercharger, against Stella with random reads, writes and bank changes | **Clean** (differences listed below) |
| A4 | Detection | Cartridge type and controllers: same result as Stella on 2,052 files | **Clean** |
| A5 | Save states | 222 cartridges continue identically after a save and a load in a new console | **Clean** |
| A6 | Controllers, switches, cheats, freeze | `atari-check inputs` | **Clean** after one fix (A6 below) |
| A7 | Commercial games | None was available for these tests | **Open** |

### How to reproduce

| Task | What it runs |
|---|---|
| `mise run test:m6502-cpu` | `tools/m6502-singlestep` on [SingleStepTests/65x02](https://github.com/SingleStepTests/65x02) `6502` (downloads about 1.1 GB into `bin/`) |
| `mise run test:atari2600` | Generates 221 cartridges (`tests/Atari/2600/gen.py`, no game data), compares the checksums of 60 frames of picture, RAM and sound with `tests/Atari/2600/expected.txt`, runs the input checks, and the save-state round trip |
| `mise run test:savestate -- <roms>` | The round trip accepts `.a26` files |

`expected.txt` was recorded from MesenCE when it matched Stella on these cartridges, so the task
needs no other emulator.

### Reference

[Stella](https://stella-emu.github.io) 8.0_pre (GPL v2 or later), built as a libretro core. The TIA
(`AtariTia`, `AtariTiaObjects.h`), the sound mixing, the frame detection, the cartridge types and the
signatures that identify them are ported from it; each file names its source. This means that A2 and
A3 show that the port is faithful. They are not an independent check of the hardware: an error in
Stella would be in both. The CPU, the RIOT, the memory map, the debugger and the input code are not
ports.

### A1. CPU

The engine is a template that runs one bus access per cycle, and is shared by the 2600 (6507) and, later,
the 7800 (6502C "Sally") and the 5200. `tools/m6502-singlestep` runs it on a flat 64 KB RAM. The
unstable instructions (`ANE`, `LXA`, `SHA`, `SHX`, `SHY`, `TAS`) give the values of the suite.

### A2. Picture and sound

`tests/Atari/2600/kernels.py` writes cartridges that draw frames with random, valid accesses to all
the TIA registers at random moments of the lines (objects, sizes, copies, positions, `HMOVE` at any
cycle, `RSYNC`, `VBLANK`, collisions, sound, `INC` on write-only registers, `PHP` with the stack on
the TIA), use the timer, and store what they read in RAM.

Results for 60 frames: 897 of 900 NTSC cartridges and 309 of 400 PAL cartridges are identical in every
pixel, byte and sample. The others differ for these reasons:

| Cartridges | Difference | Reason |
|---|---|---|
| 86 PAL | Sound only | Stella drops blocks of 262 samples when frames are longer than a TV frame, because its audio queue is full. All the other samples are the same ones |
| 5 PAL | Picture | One frame of three is 2 lines long. Stella shows the previous picture again, MesenCE shows a black one |
| 1 PAL (one of the 86) | 2 pixels | Stella repeats the picture of the previous line when no register has changed. Right after `RSYNC` this is wrong: an object that goes past the right edge continues at the left of the next line |
| 2 NTSC | RAM | Only when the joystick or a switch is held from the start: Stella applies it during the first frame, MesenCE before it |
| 1 NTSC | Not run | Random bytes make it look like the unsupported type GL |

### A3. Cartridges

`banks.py` and `special.py` write one cartridge per variant. Each one fills the ROM with random bytes,
does a few hundred random reads, writes and bank changes per frame (through mirrored addresses too),
and keeps what it reads in RAM.

Cartridges whose random bytes look like another type (they are detected as this type in both emulators)
or that read memory that nobody has written show the power-on values, which are random in Stella. The
others are identical, except for these differences, on purpose:

| Type | Stella 8.0_pre | MesenCE | Why |
|---|---|---|---|
| DPC | The chip's sound clock is 20 kHz / 1193191.67 Hz of the CPU's clock | 20 kHz / 1193181.67 Hz | The 2600's clock is 3579545 / 3 Hz. With Stella's number, the DPC cartridges are identical |
| DPC | The random number advances when the chip or a bank address is accessed | On every access to the cartridge | What the chip does, says the comment in Stella, which skips it to save time |
| 3E | A bank number that doesn't exist selects a wrong area | The number wraps around | The unused address lines are not connected |
| 3F | Reads and writes of `$00-$3F` don't reach the TIA | They do | The cartridge only listens to the bus |
| FC | A write to `$1FFC` doesn't change the bank | It does | Same latch as a read |
| 0840 | `$0880` doesn't reach the RIOT | It does | The cartridge only listens to the bus |
| RAM in the cartridge | Reading a write address gives a random value | It gives (and stores) the last value on the bus | No chip drives the bus |
| Picture | A line that isn't finished when the frame ends is discarded | It is kept | It was drawn |

Not supported, but recognized (a message gives the type): FA2, DPC+, CDF, BUS, CTY, ELF, MVC, MDM, GL,
4A50, TVBOY, EFF, DEVC. Most of them have an ARM processor that runs the game's own code.

### A4. TV format

In this order: the list of games (`Atari2600GameDatabase.inc`, generated from Stella's properties by
`tools/atari2600-database`), the name of the file (`(PAL)`, `(NTSC)`, `(SECAM)`, `PAL60`, `NTSC50`,
`PAL-M`..., with the rules of Stella), the text "PAL60" in the ROM, and last the number of lines of the
first 60 frames, with the console run in advance.

Found by the project's cartridges: MesenCE only knew the names in parentheses, so `kernel_pal_100.a26`
was PAL in Stella and depended on the number of lines in MesenCE. **Fixed**; `format_*.a26` checks the
names.

### A6. Controllers

`atari-check inputs` runs a cartridge that stores the state of all the controller lines in each line
of the picture, and checks: both joysticks, the five switches, the four paddles (position and button),
the driving controllers in both directions, the 24 keys of the keypads, no controller, cheat codes
(with and without a compare value, and at a mirrored address) and frozen memory.

- **Keypad one row late: fixed.** The lines `INPT0-3` were only updated when the CPU read them, so the
  charge of the line started from the wrong moment when the game selected another row. They are now
  updated when the game writes to port A.

### Not checked

- Commercial games (A7).
- The Supercharger with a tape recording (`.wav`): not supported. The files made of 8448-byte blocks are.
- Light gun, Trak-Ball, AtariVox, SaveKey, Kid Vid, CompuMate, MindLink and the other rare controllers: not supported.
- The random values of a real console at power-on: MesenCE has the same RAM options as its other consoles.
