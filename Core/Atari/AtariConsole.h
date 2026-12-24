#pragma once
#include "pch.h"
#include "Atari/AtariTypes.h"
#include "Atari/Carts/Atari2600Cart.h"
#include "Atari/Carts/Atari2600GameInfo.h"
#include "Shared/Interfaces/IConsole.h"
#include "Shared/SettingTypes.h"

class Emulator;
class VirtualFile;
class AtariCpu;
class AtariTia;
class AtariRiot;
class AtariMemoryManager;
class AtariControlManager;

class AtariConsole final : public IConsole
{
private:
	Emulator* _emu = nullptr;

	unique_ptr<AtariCpu> _cpu;
	unique_ptr<AtariControlManager> _controlManager;
	unique_ptr<AtariTia> _tia;
	unique_ptr<AtariRiot> _riot;
	unique_ptr<Atari2600Cart> _cart;
	unique_ptr<AtariMemoryManager> _memoryManager;

	AtariModel _model = AtariModel::Atari2600;
	Atari2600GameInfo _gameInfo = {};

	//Television standard: the palette and the timing of the frames can be different (PAL60 games)
	AtariTvSystem _detectedSystem = AtariTvSystem::Ntsc;
	bool _detected60Hz = true;
	AtariTvSystem _tvSystem = AtariTvSystem::Ntsc;
	bool _isDetectingFormat = false;

	void InitComponents(Atari2600CartType cartType, vector<uint8_t>& romData);
	static bool HasFormatTag(const string& filename, const string& tag, const string& suffix);
	bool DetectFormat(string filename, vector<uint8_t>& romData);
	void DetectFormatFromTiming(Atari2600CartType cartType, vector<uint8_t>& romData);
	void UpdateTvSystem(bool forceUpdate);

	static void PadRom(Atari2600CartType cartType, vector<uint8_t>& romData);

public:
	//.bin is shared with the Mega Drive, which is tried first and only takes files with its header
	static vector<string> GetSupportedExtensions() { return { ".a26", ".bin" }; }
	static vector<string> GetSupportedSignatures() { return {}; }

	AtariConsole(Emulator* emu);
	virtual ~AtariConsole();

	Emulator* GetEmulator() { return _emu; }
	AtariCpu* GetCpu() { return _cpu.get(); }
	AtariTia* GetTia() { return _tia.get(); }
	AtariRiot* GetRiot() { return _riot.get(); }
	AtariMemoryManager* GetMemoryManager() { return _memoryManager.get(); }

	AtariModel GetModel() { return _model; }
	AtariTvSystem GetTvSystem() { return _tvSystem; }
	bool IsDetectingFormat() { return _isDetectingFormat; }

	//Whether consecutive frames should be mixed, for games that show some objects every other frame
	bool IsFrameBlendingEnabled();

	LoadRomResult LoadRom(VirtualFile& romFile) override;

	void Reset() override;
	void RunFrame() override;
	void ProcessEndOfFrame();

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

	uint64_t GetMasterClock() override;
	uint32_t GetMasterClockRate() override;

	AudioTrackInfo GetAudioTrackInfo() override;
	void ProcessAudioPlayerAction(AudioPlayerActionParams p) override;

	AddressInfo GetAbsoluteAddress(uint32_t relAddress);
	AddressInfo GetAbsoluteAddress(AddressInfo& relAddress) override;
	AddressInfo GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType) override;

	AtariState GetState();
	void GetConsoleState(BaseState& state, ConsoleType consoleType) override;

	void InitializeRam(void* data, uint32_t length);

	void Serialize(Serializer& s) override;
};
