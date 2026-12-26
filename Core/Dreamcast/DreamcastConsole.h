#pragma once
#include "pch.h"
#include "Dreamcast/DreamcastTypes.h"
#include "Flycast/Interface/DreamcastCore.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/SettingTypes.h"
#include "Utilities/SimpleLock.h"

class Emulator;
class DreamcastControlManager;
class DreamcastDebugger;

//Sega Dreamcast. The console itself is emulated by Flycast (Flycast folder)
class DreamcastConsole final : public IConsole, public IDreamcastCoreHost
{
private:
	//Time between the moments when the drive is opened and closed, when the disc is changed
	static constexpr uint32_t OpenDriveFrames = 120;

	Emulator* _emu = nullptr;

	unique_ptr<DreamcastCore> _core;
	unique_ptr<DreamcastControlManager> _controlManager;

	uint32_t _frameCount = 0;
	DreamcastFrame _frame;
	vector<uint32_t> _emptyFrame;
	vector<uint32_t> _smallFrame; //See GetPpuFrame

	//Vibration of the gamepad: strength, and number of frames that are left
	uint16_t _vibration = 0;
	uint32_t _vibrationFrames = 0;

	//Contents of the save files. Their name is the one of the first disc, whichever disc was opened.
	string _saveName;
	vector<uint8_t> _savedMemoryCards[DreamcastInput::PortCount];
	vector<uint8_t> _savedFlash;
	uint32_t _saveCheckCounter = 0;

	//Disc that goes into the drive when the counter reaches 0
	string _nextDisc;
	uint32_t _openDriveCounter = 0;

	//The interface's thread asks for another disc, and shows the current one
	SimpleLock _discLock;
	string _romPath;
	string _requestedDisc;
	bool _hasDiscRequest = false;
	string _currentDisc;

	void LogDiscInfo(VirtualFile& romFile, const DreamcastDiscInfo& info);
	bool InitSettings(DreamcastSettings& settings);
	DreamcastVideoSettings GetVideoSettings();
	void RegisterMemory();

	void UpdateCheats();
	void ProcessDiscChange();
	void UpdateCurrentDisc();
	void UpdateVibration();
	void ProcessDebuggerEndOfFrame();
	DreamcastDebugger* GetDebugger(CpuType type);

public:
	static vector<string> GetSupportedExtensions() { return { ".gdi", ".cdi", ".cue", ".chd", ".m3u", ".elf" }; }
	static vector<string> GetSupportedSignatures() { return {}; }

	DreamcastConsole(Emulator* emu);
	virtual ~DreamcastConsole();

	Emulator* GetEmulator() { return _emu; }
	DreamcastCore* GetCore() { return _core.get(); }

	static MemoryType GetMemoryType(DreamcastMemoryId id);
	static DreamcastMemoryId GetMemoryId(MemoryType type);

	LoadRomResult LoadRom(VirtualFile& romFile) override;

	void Reset() override;
	void RunFrame() override;

	void SaveBattery() override;

	BaseControlManager* GetControlManager() override;
	ConsoleRegion GetRegion() override;
	ConsoleType GetConsoleType() override;
	vector<CpuType> GetCpuTypes() override;
	RomFormat GetRomFormat() override;
	double GetFps() override;
	PpuFrameInfo GetPpuFrame() override;
	uint32_t GetFrameCount() override;
	BaseVideoFilter* GetVideoFilter(bool getDefaultFilter) override;
	string GetHash(HashType hashType) override;

	uint64_t GetMasterClock() override;
	uint32_t GetMasterClockRate() override;

	AudioTrackInfo GetAudioTrackInfo() override;
	void ProcessAudioPlayerAction(AudioPlayerActionParams p) override;

	//Discs of the game (files), the one that is in the drive, and the one that the user wants to put in it.
	//These functions can be used by any thread, without stopping the emulation.
	vector<string> GetDiscList();
	string GetCurrentDisc();
	void ChangeDisc(string path);

	AddressInfo GetAbsoluteAddress(uint32_t relAddress, CpuType cpuType);
	AddressInfo GetAbsoluteAddress(AddressInfo& relAddress) override;
	AddressInfo GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType) override;

	//Addresses that a processor uses
	uint8_t DebugRead(uint32_t addr, CpuType cpuType);
	void DebugWrite(uint32_t addr, CpuType cpuType, uint8_t value);

	void WriteMemory(MemoryType type, uint32_t offset, uint8_t value);

	DreamcastState GetState();
	void GetConsoleState(BaseState& state, ConsoleType consoleType) override;

	void ProcessNotification(ConsoleNotificationType type, void* parameter) override;

	void Serialize(Serializer& s) override;

	//Called by the engine
	void ProcessLogMessage(bool isError, const char* message) override;
	void ProcessVibration(int port, float power, uint32_t milliseconds) override;
};
