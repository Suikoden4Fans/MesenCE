#include "pch.h"
#include "Atari/AtariMemoryManager.h"

AtariMemoryManager::AtariMemoryManager(Emulator* emu, AtariConsole* console, AtariCpuState* cpuState)
{
	_emu = emu;
	_console = console;
	_cheatManager = emu->GetCheatManager();
	_cpuState = cpuState;
}
