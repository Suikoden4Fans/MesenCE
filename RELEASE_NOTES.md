# MesenCE 2.2.1.1

For Windows 10 and 11 (64-bit). Unzip the file and start `Mesen.exe`.

This is the first release of this version of MesenCE. Everything below is new compared with the original MesenCE 2.2.1.

## New consoles

- **Nintendo DS**: both screens, touch screen with the mouse, sound, saved games. No BIOS needed.
- **Atari 2600**, **Atari 7800** and **Atari Lynx**. No BIOS needed.
- **Sega Genesis / Mega Drive** and **32X**. No BIOS needed.
- **Sega CD / Mega-CD**. This one needs its BIOS.

Save states, rewind, movies, the memory viewer, memory search and the debugger work with all of them. Cheats work with the
Nintendo DS, the Atari consoles and the Genesis.

## New functions

- Save states without compression: "Save As Uncompressed" and "Load As Uncompressed".
- The games of the new consoles (except Sega CD) also open from `.zip` and `.7z` files.
- Freeze and Unfreeze in the memory viewer, for Genesis, Atari and Nintendo DS games.
- "Check for updates" finds the new versions of this project.

## Corrected

- Memory search: no error anymore with 32-bit values.
- The emulator starts on a PC without a sound device.
- Small corrections for the NES and the Game Boy, by Brian Gyss.

## Not yet

- Nintendo DS: Wi-Fi, games that only work on the DSi, and the debugger's windows for tiles, sprites, colors, events and registers.
- Atari 2600: cartridges with an ARM processor.

The complete list, with all the details: [CHANGELOG.md](https://github.com/Suikoden4Fans/MesenCE/blob/master/CHANGELOG.md).

## Thanks

The Genesis, Sega CD and 32X are the work of [Brian Gyss](https://github.com/bgyss/MesenCE). The Nintendo DS uses
[melonDS](https://github.com/melonDS-emu/melonDS), the Atari 2600 uses parts of [Stella](https://github.com/stella-emu/stella), the
Atari Lynx is based on [Gearlynx](https://github.com/drhelius/Gearlynx), and the Atari 7800 on the
[k7800](https://github.com/MiSTer-devel/Atari7800_MiSTer) core. MesenCE is made by Sour and the
[MesenCE contributors](https://github.com/nesdev-org/MesenCE). Please don't report problems of this version to them.
