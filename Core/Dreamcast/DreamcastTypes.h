#pragma once
#include "pch.h"
#include "Shared/BaseState.h"

//SH-4, the main processor
struct DreamcastSh4State : public BaseState
{
	uint64_t CycleCount;
	uint32_t R[16];
	uint32_t PC;
};

//ARM7DI, the sound processor
struct DreamcastArm7State : public BaseState
{
	uint64_t CycleCount;
	uint32_t R[16];
	uint32_t CPSR;
	bool Stopped; //Turned off by the game
};

struct DreamcastPpuState : public BaseState
{
	uint32_t FrameCount;
	uint32_t Scanline;
	uint32_t Cycle;
};

struct DreamcastState
{
	DreamcastSh4State Cpu;
	DreamcastArm7State SoundCpu;
	DreamcastPpuState Ppu;
};
