#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "DreamcastCore.h"

//What the engine asks for (files, time...) and what it gives (sound, messages...). Shared by the files of this folder.
struct DreamcastHost
{
	static constexpr int PortCount = DreamcastInput::PortCount;

	IDreamcastCoreHost* Callbacks = nullptr;
	std::string BiosPath;
	uint32_t Time = 0; //Seconds since 1970: time of the console when it's turned on

	//Contents of the memories that keep the saved data, when the engine turns a device on
	std::vector<uint8_t> MemoryCards[PortCount];
	std::vector<uint8_t> Flash;

	std::vector<int16_t> Audio;

	//Must be called once, before the engine is used
	static void InstallFaultHandler();
	static uint32_t GetClockSeconds();
};

extern DreamcastHost EngineHost;
