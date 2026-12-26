# Nintendo DS: what was checked, and what was found

The console (`Core/NDS`) uses melonDS's core (`MelonDS/`, exact copies of its files, commit `068ef39`). This project doesn't
check the accuracy of melonDS itself: these checks are for everything around it (controls, save states, cheats, saved data,
memory viewer, frozen memory, speed), and for what melonDS expects from the program that uses it.

## How it is checked

`mise run test:nds`:

1. The files in `MelonDS/src` are the same as melonDS's (`MelonDS/vendor.py check`).
2. Five programs written for this (`tests/NDS`) run for 60 frames with random input. The checksums of each picture, of 8
   memories after each frame and of the sound must be the recorded ones: normally, with the 3D pictures drawn by another
   thread, with the debugger, and with garbage in newly allocated memory (N1).
3. `nds-check features`: the 12 buttons, touch positions (keys, mouse, both screen layouts), microphone, lid, Action Replay
   codes, frozen bytes, memory viewer, saved data, files that can't be used, save states, and a game that runs in its own
   thread while another thread pauses it, changes memory, saves, loads and rewinds. The same checks also ran with
   AddressSanitizer.
4. `savestate-roundtrip`: a state loaded in a new console gives the same complete state in each of the next frames.

The Windows build gives the same checksums as the Linux one (Clang on both; compared on 25 December 2026).

There are no commercial games in the tests.

## Findings

### N1. White screens in the second game: melonDS has variables without a start value

- **Reproduction:** run two consoles in the same process, or run one with `MALLOC_PERTURB_=170`: all the pictures of `screens`
  and `tiles` are white, or have another brightness, while RAM and sound are right.
- **Cause:** `GPU::MasterBrightnessA/B` and other members (valgrind lists reads in `Mic`, `NDS::Reset`, `NDS::ScheduleEvent` and
  `GPU::StartScanline`) are never set before they are read. New memory of the operating system is filled with zeros, which hides
  it until memory is used again.
- **Fix (in this project's code):** `NdsEngine::operator new` fills the memory with zeros. GCC could remove that
  (`-flifetime-dse`), so its builds use `-fno-lifetime-dse`. valgrind then finds nothing in the five programs.
- **Test:** `nds-check programs` compares runs in one process, and runs again with `MALLOC_PERTURB_=170`.

### N2. A state loaded just after the start stops the game: the shared RAM's mapping isn't restored

- **Reproduction:** `savestate-roundtrip` on `memory.nds`: 76 bytes of the shared RAM differ in the first frame.
- **Cause:** `NDS::DoSavestate` reads `WRAMCnt`, then calls `MapSharedWRAM(WRAMCnt)`, which returns at once when the value is
  equal to `WRAMCnt`. When the console had another mapping before (e.g. just after the start), the processors use the wrong
  half of the shared RAM. The ARM7's program is often there.
- **Fix:** `NdsEngine::LoadState` changes the mapping, then loads the state again, because the processors have already used the
  old addresses.
- **Test:** `memory.nds` has its ARM7 program in the shared RAM and changes the mapping: `nds-check` (save states) and
  `savestate-roundtrip` fail without the fix.

### N3. The first picture after loading a state is wrong

- **Reproduction:** compare the pictures after loading a state with the ones after saving it: the first one has the 3D picture
  of before, and no sprites on the first line. While rewinding, 3D games would blink twice per second.
- **Cause:** melonDS draws the 3D picture and the sprites of line 0 before the frame starts, and doesn't store them.
- **Fix:** `NdsEngine::DrawStartOfFrame` draws them again after loading. The thread for 3D pictures is stopped while the state is
  loaded, because its data changes.
- **Test:** `nds-check` (save states) compares every picture.

### N4. Rewinding stopped the emulation for 2 frames, twice per second

- **Measurement** (2-core virtual machine): 8 ms to save a state of 6.6 MB, 17 to 24 ms to compress it, on the emulation thread,
  every 30 frames.
- **Fix:** states above 2 MB are compressed by another thread (`RewindData`). About 9 ms stay on the emulation thread. The
  other systems have smaller states: nothing changes for them.
- **Test:** `nds-check` (running game: rewind) goes back and compares the program's own frame counter.

### N5. Cheats only work in the ARM7's vertical blank interrupt

Not a bug: like the real Action Replay, melonDS applies the codes when the game's ARM7 receives this interrupt. The first
test program didn't use interrupts, and its cheats did nothing. `idle7.c` uses the interrupt, like the games.

### N6. MesenCE crashed at the start on a PC without a sound device (Windows)

- **Reproduction:** start any version (also the ones before the DS) on a GitHub Windows machine, which has no sound device: access
  violation in `MesenCore.dll`. With `--noaudio` it starts.
- **Cause:** `WasapiSoundManager::InitializeAudio` went on with a null device after `GetDefaultAudioEndpoint` had failed.
- **Fix:** it returns, and the emulator runs without sound.

## Judgment calls

- melonDS's replacement BIOS is always used, with settings for language, name, color and birthday, so that no files of a real
  console are needed. A few programs that need the real BIOS don't work.
- Only the interpreter is used, not the JIT compiler: the memory viewer and the debugger must see every access.
- The access colors of the memory viewer cost time: a game runs at 50 to 80 % of its maximum speed while a debugger window is open.
- The state contains 4 of the 16 MB of melonDS's main RAM: the rest only exists on the DSi.
- The save file is written 60 frames after the game's last write to its save memory, not only when the game is closed.
- A few files are copies of the cartridge whose first 2 KB of the program are still encrypted. The key is in the real BIOS, so
  they can't work: a message says so. They are recognized by the header's checksum of `$4000-$7FFF`, which is the one of the
  encrypted data.
- Freezing works on the main RAM, the shared RAM, the ARM7's RAM and the two TCMs, for writes of any size by both processors and
  by DMA. The TCMs are written again before each instruction, because melonDS doesn't use its bus functions for them.

## Not done

- The complete debugger (breakpoints, step, disassembly, trace) for both processors.
- Wi-Fi, DSi, GBA cartridges in the second slot, the real BIOS and firmware.
