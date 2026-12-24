#include "pch.h"
#include "Atari/AtariConsole.h"
#include "Atari/Atari2600MemoryManager.h"
#include "Atari/AtariControlManager.h"
#include "Atari/AtariCpu.h"
#include "Atari/AtariDefaultVideoFilter.h"
#include "Atari/AtariFormatDetector.h"
#include "Atari/AtariRiot.h"
#include "Atari/AtariTia.h"
#include "Atari/Carts/Atari2600BankedCarts.h"
#include "Atari/Carts/Atari2600CartAr.h"
#include "Atari/Carts/Atari2600RomSearch.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MessageManager.h"
#include "Utilities/Serializer.h"
#include "Utilities/StringUtilities.h"
#include "Utilities/VirtualFile.h"

AtariConsole::AtariConsole(Emulator* emu)
{
	_emu = emu;
}

AtariConsole::~AtariConsole()
{
}

LoadRomResult AtariConsole::LoadRom(VirtualFile& romFile)
{
	vector<uint8_t> romData;
	romFile.ReadFile(romData);

	static constexpr size_t maxSize = 512 * 1024;
	if(romData.empty() || romData.size() > maxSize || (romFile.GetFileExtension() == ".bin" && romData.size() < 1024)) {
		return romFile.GetFileExtension() == ".bin" ? LoadRomResult::UnknownType : LoadRomResult::Failure;
	}

	_gameInfo = Atari2600GameInfo::Get(romData);
	Atari2600CartType cartType = Atari2600Cart::DetectType(romData);
	if(!Atari2600Cart::IsSupported(cartType)) {
		MessageManager::DisplayMessage("Error", string("This type of Atari 2600 cartridge is not supported: ") + Atari2600Cart::GetTypeName(cartType));
		return LoadRomResult::Failure;
	}
	PadRom(cartType, romData);

	if(!DetectFormat(romFile.GetFileName(), romData)) {
		DetectFormatFromTiming(cartType, romData);
	}
	InitComponents(cartType, romData);

	return LoadRomResult::Success;
}

void AtariConsole::PadRom(Atari2600CartType cartType, vector<uint8_t>& romData)
{
	typedef Atari2600CartType T;
	size_t size = 0;
	switch(cartType) {
		default: break;
		case T::Rom2K: size = 0x800; break;
		case T::Rom4K:
		case T::Rom4KSC: size = 0x1000; break;
		case T::FA: size = 0x3000; break;
		case T::DPC: size = 0x2800; break;

		case T::F8:
		case T::F8SC:
		case T::UA:
		case T::H0840:
		case T::H0FA0:
		case T::E0:
		case T::H03E0:
		case T::FE: size = 0x2000; break;

		case T::F6:
		case T::F6SC:
		case T::JANE: size = 0x4000; break;

		case T::F4:
		case T::F4SC: size = 0x8000; break;

		case T::F0:
		case T::EF:
		case T::EFSC:
		case T::X07: size = 0x10000; break;

		case T::DF:
		case T::DFSC: size = 0x20000; break;

		case T::BF:
		case T::BFSC: size = 0x40000; break;

		case T::SB:
		case T::FC:
			//The number of banks has to be a power of 2
			size = 0x1000;
			while(size < romData.size()) {
				size *= 2;
			}
			break;

		case T::Bank3F:
		case T::Bank3E:
		case T::Bank3EX:
		case T::Bank3EP:
		case T::E7:
		case T::CV: size = (std::max<size_t>(romData.size(), 0x800) + 0x7FF) & ~0x7FF; break;

		case T::WD:
			if(romData.size() == 0x2003) {
				//Bad dump of Pink Panther: banks 2 and 3 are swapped
				std::swap_ranges(romData.begin() + 0x800, romData.begin() + 0xC00, romData.begin() + 0xC00);
			}
			size = 0x2000;
			break;

		case T::AR: Atari2600CartAr::PrepareRom(romData); return;
	}

	if(size) {
		if(cartType == T::Rom2K && romData.size() < size) {
			//Smaller than 2 KB: repeated
			size_t originalSize = 64;
			while(originalSize < romData.size()) {
				originalSize *= 2;
			}
			romData.resize(originalSize, 0);
			while(romData.size() < size) {
				romData.insert(romData.end(), romData.begin(), romData.begin() + originalSize);
			}
		}
		romData.resize(size, 0);
	}
}

void AtariConsole::InitComponents(Atari2600CartType cartType, vector<uint8_t>& romData)
{
	_memoryManager.reset();

	_cpu.reset(new AtariCpu());
	_controlManager.reset(new AtariControlManager(_emu, this));
	_controlManager->SetGameInfo(_gameInfo);
	_tia.reset(new AtariTia(_emu, this, _controlManager.get()));
	_riot.reset(new AtariRiot(_controlManager.get()));
	_cart = Atari2600Cart::Create(cartType, romData);
	if(cartType == Atari2600CartType::UA && _gameInfo.UaSwapped) {
		((Atari2600ConsoleHotspotCart*)_cart.get())->SwapHotspots();
	}
	_memoryManager.reset(new Atari2600MemoryManager(_emu, this, &_cpu->GetState(), _tia.get(), _riot.get(), _cart.get(), cartType, romData));

	UpdateTvSystem(true);

	_cpu->Init(_emu, _memoryManager.get());
	_cpu->Reset(false);

	//The position of the beam when the console is turned on is arbitrary: start with a new line
	_tia->ResetClock();
}

bool AtariConsole::HasFormatTag(const string& filename, const string& tag, const string& suffix)
{
	static const string separators = " _-([<";
	static const string endSeparators = " _-)]>.";
	for(size_t pos = filename.find(tag); pos != string::npos; pos = filename.find(tag, pos + 1)) {
		size_t end = pos + tag.size();
		if(pos == 0 || separators.find(filename[pos - 1]) == string::npos || end >= filename.size()) {
			continue;
		}

		if(!suffix.empty()) {
			//e.g. PAL60, PAL-60
			if(filename[end] == ' ' || filename[end] == '_' || filename[end] == '-') {
				end++;
			}
			if(filename.compare(end, suffix.size(), suffix) != 0) {
				continue;
			}
			end += suffix.size();
		}

		if((!suffix.empty() && isdigit((uint8_t)suffix[0])) || (end < filename.size() && endSeparators.find(filename[end]) != string::npos)) {
			return true;
		}
	}
	return false;
}

bool AtariConsole::DetectFormat(string filename, vector<uint8_t>& romData)
{
	typedef Atari2600GameInfo::VideoFormat Format;
	static constexpr struct
	{
		const char* Tag;
		const char* Suffix;
		Format VideoFormat;
	} tags[8] = {
		{ "ntsc", "50", Format::Ntsc50 },
		{ "pal", "n", Format::Ntsc50 },
		{ "pal", "60", Format::Pal60 },
		{ "secam", "60", Format::Secam60 },
		{ "ntsc", "", Format::Ntsc },
		{ "pal", "m", Format::Ntsc },
		{ "pal", "", Format::Pal },
		{ "secam", "", Format::Secam }
	};

	Format format = _gameInfo.Format;
	if(format == Format::Unknown) {
		//Many files have the format in their name, e.g. "Game (1983) (Company) (PAL).bin" (same rules as Stella)
		string name = StringUtilities::ToLower(filename);
		for(auto& tag : tags) {
			if(HasFormatTag(name, tag.Tag, tag.Suffix)) {
				format = tag.VideoFormat;
				break;
			}
		}
	}

	if(format == Format::Unknown && Atari2600RomSearch(romData).HasAny({ { 'P', 'A', 'L', '6', '0' }, { 'P', 'A', 'L', ' ', '6', '0' }, { 'P', 'A', 'L', '-', '6', '0' } })) {
		format = Format::Pal60;
	}

	switch(format) {
		case Format::Unknown: return false;
		case Format::Ntsc:
		case Format::Ntsc50: _detectedSystem = AtariTvSystem::Ntsc; break;
		case Format::Pal:
		case Format::Pal60: _detectedSystem = AtariTvSystem::Pal; break;
		case Format::Secam:
		case Format::Secam60: _detectedSystem = AtariTvSystem::Secam; break;
	}
	_detected60Hz = format == Format::Ntsc || format == Format::Pal60 || format == Format::Secam60;
	return true;
}

void AtariConsole::DetectFormatFromTiming(Atari2600CartType cartType, vector<uint8_t>& romData)
{
	//Run the game for about 1 second, and look at the number of lines of its frames
	_detectedSystem = AtariTvSystem::Ntsc;
	_detected60Hz = true;
	_isDetectingFormat = true;
	InitComponents(cartType, romData);

	AtariFormatDetector detector;
	_tia->SetFormatDetector(&detector);
	for(uint32_t i = 0; i < 61; i++) {
		//Try to start the game, some of them have a different timing on the title screen
		_controlManager->SetSimulatedInput(i == 20);
		while(detector.GetFrameCount() == i) {
			_cpu->Exec();
		}
	}
	_tia->SetFormatDetector(nullptr);

	_isDetectingFormat = false;
	if(detector.Is50Hz()) {
		_detectedSystem = AtariTvSystem::Pal;
		_detected60Hz = false;
	}
}

void AtariConsole::UpdateTvSystem(bool forceUpdate)
{
	AtariTvSystem tvSystem = _detectedSystem;
	bool is60Hz = _detected60Hz;
	if(!_isDetectingFormat) {
		switch(_emu->GetSettings()->GetAtari2600Config().TvFormat) {
			case Atari2600TvFormat::Auto: break;
			case Atari2600TvFormat::Ntsc:
				tvSystem = AtariTvSystem::Ntsc;
				is60Hz = true;
				break;
			case Atari2600TvFormat::Pal:
				tvSystem = AtariTvSystem::Pal;
				is60Hz = false;
				break;
			case Atari2600TvFormat::Secam:
				tvSystem = AtariTvSystem::Secam;
				is60Hz = false;
				break;
			case Atari2600TvFormat::Pal60:
				tvSystem = AtariTvSystem::Pal;
				is60Hz = true;
				break;
		}
	}

	if(_tvSystem != tvSystem || _tia->Is60Hz() != is60Hz || forceUpdate) {
		_tvSystem = tvSystem;
		_tia->SetFrameLayout(is60Hz);
	}
}

bool AtariConsole::IsFrameBlendingEnabled()
{
	switch(_emu->GetSettings()->GetAtari2600Config().BlendFrames) {
		default:
		case Atari2600BlendMode::Auto: return _gameInfo.Flickers;
		case Atari2600BlendMode::Always: return true;
		case Atari2600BlendMode::Never: return false;
	}
}

void AtariConsole::Reset()
{
	//The console's Reset switch doesn't reset the CPU (games read it like a button): behave like power cycle
	_emu->ReloadRom(true);
}

void AtariConsole::RunFrame()
{
	UpdateTvSystem(false);

	uint32_t frame = _tia->GetFrameCount();
	while(frame == _tia->GetFrameCount()) {
		_cpu->Exec();
	}

	_tia->PlayQueuedAudio();
}

void AtariConsole::ProcessEndOfFrame()
{
	_controlManager->UpdateControlDevices();
	_controlManager->UpdateInputState();
	_tia->UpdatePots();
}

void AtariConsole::SaveBattery()
{
}

BaseControlManager* AtariConsole::GetControlManager()
{
	return _controlManager.get();
}

ConsoleRegion AtariConsole::GetRegion()
{
	return _tia->Is60Hz() ? ConsoleRegion::Ntsc : ConsoleRegion::Pal;
}

ConsoleType AtariConsole::GetConsoleType()
{
	return ConsoleType::Atari;
}

vector<CpuType> AtariConsole::GetCpuTypes()
{
	return { CpuType::Atari };
}

RomFormat AtariConsole::GetRomFormat()
{
	return RomFormat::Atari2600;
}

uint64_t AtariConsole::GetMasterClock()
{
	//Color clocks
	return _cpu->GetCycleCount() * 3;
}

uint32_t AtariConsole::GetMasterClockRate()
{
	switch(_tvSystem) {
		default:
		case AtariTvSystem::Ntsc: return 3579545;
		case AtariTvSystem::Pal: return 3546894;
		case AtariTvSystem::Secam: return 3562500;
	}
}

double AtariConsole::GetFps()
{
	return (double)GetMasterClockRate() / (AtariTia::ClocksPerLine * _tia->GetTimingLines());
}

BaseVideoFilter* AtariConsole::GetVideoFilter(bool getDefaultFilter)
{
	return new AtariDefaultVideoFilter(_emu, this);
}

PpuFrameInfo AtariConsole::GetPpuFrame()
{
	PpuFrameInfo frame = {};
	frame.FirstScanline = 0;
	frame.FrameCount = _tia->GetFrameCount();
	frame.Width = AtariTia::ScreenWidth;
	frame.Height = _tia->GetScreenHeight();
	frame.ScanlineCount = _tia->GetLinesLastFrame();
	frame.CycleCount = AtariTia::ClocksPerLine;
	frame.FrameBufferSize = frame.Width * frame.Height * sizeof(uint16_t);
	frame.FrameBuffer = (uint8_t*)_tia->GetScreenBuffer(false);
	return frame;
}

uint32_t AtariConsole::GetFrameCount()
{
	return _tia->GetFrameCount();
}

AudioTrackInfo AtariConsole::GetAudioTrackInfo()
{
	return {};
}

void AtariConsole::ProcessAudioPlayerAction(AudioPlayerActionParams p)
{
}

AddressInfo AtariConsole::GetAbsoluteAddress(uint32_t relAddress)
{
	return _memoryManager->GetAbsoluteAddress((uint16_t)relAddress);
}

AddressInfo AtariConsole::GetAbsoluteAddress(AddressInfo& relAddress)
{
	return GetAbsoluteAddress(relAddress.Address);
}

AddressInfo AtariConsole::GetRelativeAddress(AddressInfo& absAddress, CpuType cpuType)
{
	return { _memoryManager->GetRelativeAddress(absAddress), MemoryType::AtariMemory };
}

AtariState AtariConsole::GetState()
{
	AtariState state = {};
	state.Cpu = _cpu->GetState();
	state.Tia = _tia->GetState();
	state.Riot = _riot->GetState();
	_cart->GetState(state.Cart);
	state.Model = _model;
	state.TvSystem = _tvSystem;
	return state;
}

void AtariConsole::GetConsoleState(BaseState& state, ConsoleType consoleType)
{
	(AtariState&)state = GetState();
}

void AtariConsole::InitializeRam(void* data, uint32_t length)
{
	EmuSettings* settings = _emu->GetSettings();
	settings->InitializeRam(settings->GetAtari2600Config().RamPowerOnState, data, length);
}

void AtariConsole::Serialize(Serializer& s)
{
	SV(_cpu);
	SV(_tia);
	SV(_riot);
	SV(_controlManager);
	SV(_memoryManager);
	SV(_cart);
}
