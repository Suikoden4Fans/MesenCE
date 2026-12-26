# Sega Saturn: what was checked, and what was found

The console (`Core/Saturn`) uses the core of Beetle Saturn, the libretro team's version of Mednafen (`BeetleSaturn/`, commit `863e876`,
with the small changes of `patches/mesen.patch`). This project doesn't check the accuracy of Mednafen itself: these checks are for
everything around it (controllers, save states, cheats, saved data, discs, memory viewer, frozen memory), and for what the engine
expects from the program that uses it.

## How it is checked

`mise run test:saturn`:

1. The files in `BeetleSaturn/src` are Beetle Saturn's, plus the patch (`BeetleSaturn/vendor.py check`).
2. Eleven programs written for this (`tests/Saturn/src/main.c`) take the place of the console's BIOS, which isn't in this project. They
   run for 90 frames (300 for the disc) with random input. The checksums of each picture, of 9 memories after each frame, and of the
   sound must be the recorded ones: normally, with the memory viewer looking at the memory of the 3 processors, and with garbage in
   newly allocated memory. The programs show pictures in 4 modes (320x224, 352x240, 640x224, 704x448 interlaced) with
   backgrounds, sprites and polygons, read the controllers, save data in the console and in a cartridge, read sectors and play the
   music of a disc, play sounds with a program for the 68000, compute with both SH-2 processors, and write to all the memories in all
   the ways that exist (8, 16 and 32 bits, with and without the cache, DMA of the SCU and of the SH-2).
3. `saturn-check features`: the 13 buttons of both control pads (keys, turbo), mouse, light gun in both ports (position of the beam,
   trigger, reload), picture sizes with all the video settings, Action Replay codes with conditions, every byte of 10 blocks of memory
   frozen while the program writes to it, the memory viewer (values, addresses, changes seen by the program through the
   processor's cache, changes seen in the picture), saved data and its files, 4 types of cartridges, discs as `.cue`, `.ccd`, `.chd` and
   `.m3u`, files that can't be used, a missing BIOS, a game with 2 discs, save states of 7 programs in the same console and in a new one,
   2 consoles used in turns, and a game that runs in its own thread while another thread pauses it, changes memory, saves, loads
   and rewinds.

There are no commercial games in the tests, and no BIOS. Commercial games couldn't be tried during the development.

## Findings

### S1. Both cores of Mednafen's Saturn have one console only

- **Problem:** all the state of the engine is in global variables. MesenCE creates the new console before it deletes the old one
  when the game changes, and the history viewer uses a second console while the first one waits.
- **Solution:** `SaturnCore` keeps the state, the backup memory and the frozen bytes of the consoles that aren't in use, and gives the
  engine to the one that needs it.
- **Test:** "2 consoles in turns": both give the same pictures, memory and sound as one console alone. "second console" while
  the first one runs in its own thread.

### S2. The second controller had no effect

- **Reproduction:** `saturn-check features`, buttons: port 2 always answers "nothing connected" (`$F0`).
- **Cause:** the engine has 12 numbers for the controllers. The second port is number 6 only when the first port has a multitap (6
  controllers), and number 1 without (`MapPorts` in `smpc.c`).
- **Fix:** `SaturnCore::Impl::GetEnginePort`.

### S3. Opposite directions make the console see another type of controller

- **Reproduction:** all the buttons pressed at the same time: the console's I/O chip finds something else than a control pad, and the
  program gets other data.
- **Cause:** like on a real console. The type is computed from the same pins as the directions: "left and right" together change it.
- **Decision:** opposite directions are always ignored, and there is no setting to allow them.

### S4. The first high resolution picture after loading a state had lines of another picture

- **Reproduction:** save states of `picture704`: every other line of the first picture is wrong. While rewinding, this would be seen
  twice per second.
- **Cause:** interlaced pictures are made of 2 halves, drawn one after the other. The state doesn't have the previous half.
- **Fix:** `FillMissingField` in `SaturnGlue.c` uses the lines of the new half twice, for one picture.

### S5. The engine draws a cross at the position of the light gun

- MesenCE has its own cursor for light guns: the engine's one is turned off (`setting_gun_crosshair`).

### S6. Clang needs more than 10 minutes for the sound processor

- **Cause:** `m68k.c` includes the 65536 instructions of the 68000 in one function.
- **Solution:** Beetle Saturn has a second version in 2 parts for the compilers that can't handle the first one. `Interface/M68k.c`
  uses it (15 seconds). The code is the same.

### S7. Alignment of the caches on Windows

- **Problem:** with Microsoft's headers, Clang doesn't define `__GNUC__`: `MDFN_ALIGN` of `mednafen-types.h` did nothing, but the processor's
  cache is read with SSE instructions that need aligned addresses.
- **Fix:** in the patch: Clang uses the same definitions on Windows as on Linux.
