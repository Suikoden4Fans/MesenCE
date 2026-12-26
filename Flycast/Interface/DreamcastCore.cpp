#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include "DreamcastCore.h"
#include "DreamcastHost.h"
#include "DreamcastVideo.h"
#include "types.h"
#include "cfg/option.h"
#include "cheats.h"
#include "emulator.h"
#include "hw/aica/aica_if.h"
#include "hw/flashrom/nvmem.h"
#include "hw/maple/maple_devs.h"
#include "hw/maple/maple_if.h"
#include "hw/mem/addrspace.h"
#include "hw/pvr/pvr_mem.h"
#include "hw/pvr/pvr_regs.h"
#include "hw/pvr/Renderer_if.h"
#include "hw/pvr/spg.h"
#include "hw/sh4/sh4_mem.h"
#include "hw/sh4/sh4_sched.h"
#include "imgread/common.h"
#include "reios/reios.h"
#include "rend/osd.h"
#include "serialize.h"
#include "vmu_xhair.h"
#include "../../Utilities/DiscList.h"

static_assert((int)DreamcastButtons::X == DC_BTN_X && (int)DreamcastButtons::Start == DC_BTN_START && (int)DreamcastButtons::Right == DC_DPAD_RIGHT);

struct DreamcastCore::Impl
{
	IDreamcastCoreHost* Host = nullptr;
	DreamcastSettings Settings;
	DreamcastVideoSettings VideoSettings;
	DreamcastDiscInfo DiscInfo;
	std::string Disc; //In the drive, empty when it's open
	DreamcastDeviceInput Devices[DreamcastInput::PortCount];
	std::vector<Cheat> Cheats;
	std::string Error; //The engine has stopped
	DreamcastFrame LastFrame;
	std::vector<uint32_t> Pixels[2]; //Another thread can still use the last picture during the next frame
	int CurrentPicture = 0;

	//Frozen bytes of each memory: offset and value
	std::map<uint32_t, uint8_t> Frozen[(int)DreamcastMemoryId::Count];

	//Only while the engine is used by another console
	std::vector<uint8_t> StoredState;
	std::vector<uint8_t> StoredMemoryCards[DreamcastInput::PortCount];
	std::vector<uint8_t> StoredFlash;

	bool Load();
	void Unload();
	bool Activate();
	void Suspend();
	bool HasSameConsole(const Impl& other);
	void ApplyVideoSettings();
	bool SelectDevices(const DreamcastInput& input);
	void WriteInput(const DreamcastInput& input);
	void ApplyCheats();
	void RequestFrozenCheck();
	bool SelectDisc(const std::string& path);
	std::string FindDisc(const std::string& name);
	void ProcessError(const char* action, const std::exception& error);

	bool WriteState(std::vector<uint8_t>& out);
	bool ReadState(const uint8_t* data, uint32_t size);
	std::vector<uint8_t> ReadMemoryCard(int port);
	std::vector<uint8_t> ReadFlash();
};

//The console that is in the engine, and the one that is running a frame
static DreamcastCore::Impl* activeCore = nullptr;
static std::atomic<DreamcastCore::Impl*> runningCore { nullptr };
static std::recursive_timed_mutex engineMutex;
static bool hasFrozenBytes = false;
static int frozenCheckId = -1;

//Must exist while something of the engine is used
class DreamcastLock
{
private:
	bool _isLocked = false;
	bool _hasAccess = false;
	bool _hasGraphics = false;

public:
	DreamcastLock(const DreamcastCore::Impl* core)
	{
		for(int i = 0; i < 500 && !_hasAccess; i++) {
			_isLocked = engineMutex.try_lock_for(std::chrono::milliseconds(10));
			//The debugger can stop a console in the middle of a frame: other threads can use this console then
			_hasAccess = _isLocked || (core && runningCore == core);
		}
		if(_isLocked && !runningCore) {
			_hasGraphics = true;
			DreamcastVideo::Begin();
		}
	}

	~DreamcastLock()
	{
		if(_hasGraphics) {
			DreamcastVideo::End();
		}
		if(_isLocked) {
			engineMutex.unlock();
		}
	}

	bool HasAccess() { return _hasAccess; }
};

static std::string GetFileName(const std::string& path)
{
	auto text = std::filesystem::u8path(path).filename().u8string();
	return std::string(text.begin(), text.end());
}

static std::string GetText(const char* text, size_t size)
{
	std::string result(text, size);
	result = result.substr(0, result.find('\0'));
	size_t end = result.find_last_not_of(' ');
	return end == std::string::npos ? "" : result.substr(0, end + 1);
}

static uint8_t* GetEngineMemory(DreamcastMemoryId id, uint32_t& size)
{
	switch(id) {
		default: size = 0; return nullptr;
		case DreamcastMemoryId::WorkRam: size = RAM_SIZE; return &mem_b[0];
		case DreamcastMemoryId::VideoRam: size = VRAM_SIZE; return &vram[0];
		case DreamcastMemoryId::SoundRam: size = ARAM_SIZE; return &aica::aica_ram[0];
		case DreamcastMemoryId::Bios: size = settings.platform.bios_size; return nvmem::getBiosData();
		case DreamcastMemoryId::Flash: size = settings.platform.flash_size; return nvmem::getFlashData();
	}
}

//Puts the values of the frozen bytes back, a few microseconds (of the console) after the game has changed them
static int CheckFrozenBytes(int tag, int cycles, int jitter, void* arg)
{
	if(!activeCore || !hasFrozenBytes) {
		return 0;
	}
	for(int id = 1; id < (int)DreamcastMemoryId::Count; id++) {
		if(!activeCore->Frozen[id].empty()) {
			uint32_t size;
			uint8_t* memory = GetEngineMemory((DreamcastMemoryId)id, size);
			for(auto& frozen : activeCore->Frozen[id]) {
				if(memory[frozen.first] != frozen.second) {
					memory[frozen.first] = frozen.second;
				}
			}
		}
	}
	return SH4_TIMESLICE;
}

static void ProcessVibration(u32 port, float power, float inclination, u32 duration)
{
	if(EngineHost.Callbacks) {
		EngineHost.Callbacks->ProcessVibration((int)port, power, duration);
	}
}

//Only once: the engine stays in memory
static bool InitEngine()
{
	static bool isInitialized = false;
	if(!isInitialized) {
		if(!addrspace::reserve()) {
			return false;
		}
		DreamcastHost::InstallFaultHandler();
		MapleConfigMap::UpdateVibration = ProcessVibration;
		emu.init();
		frozenCheckId = sh4_sched_register(0, CheckFrozenBytes);
		isInitialized = true;
	}
	return true;
}

DreamcastCore::DreamcastCore()
{
	_impl.reset(new Impl());
}

DreamcastCore::~DreamcastCore()
{
	std::lock_guard<std::recursive_timed_mutex> lock(engineMutex);
	if(activeCore == _impl.get()) {
		DreamcastVideo::Begin();
		_impl->Unload();
		DreamcastVideo::End();
	}
}

bool DreamcastCore::ReadDiscInfo(const std::string& path, bool& isDreamcastDisc, DreamcastDiscInfo& info)
{
	isDreamcastDisc = false;
	std::vector<std::string> discs = DiscList::GetDiscs(path);
	if(discs.empty()) {
		return false;
	}

	std::unique_ptr<::Disc> disc;
	try {
		disc.reset(OpenDisc(DiscList::IsListFile(path) ? discs[0] : path));
	} catch(const std::exception&) {
		return false;
	}
	if(!disc || disc->sessions.empty()) {
		return false;
	}

	uint8_t sector[2048] = {};
	disc->ReadSectors(disc->GetBaseFAD(), 1, sector, sizeof(sector));
	ip_meta_t header;
	memcpy(&header, sector, sizeof(header));
	isDreamcastDisc = memcmp(header.hardware_id, "SEGA SEGAKATANA ", 16) == 0;
	info.ProductId = GetText(header.product_number, sizeof(header.product_number));
	info.Title = GetText(header.software_name, sizeof(header.software_name));
	info.Areas = GetText(header.area_symbols, sizeof(header.area_symbols));
	info.Areas.erase(std::remove(info.Areas.begin(), info.Areas.end(), ' '), info.Areas.end());
	if(header.disk_num[0] >= '1' && header.disk_num[0] <= '9' && header.disk_num[1] == '/' && header.disk_num[2] >= header.disk_num[0] && header.disk_num[2] <= '9') {
		info.DiscNumber = header.disk_num[0] - '0';
		info.DiscCount = header.disk_num[2] - '0';
	}
	return true;
}

std::unique_ptr<DreamcastCore> DreamcastCore::Create(IDreamcastCoreHost* host, const DreamcastSettings& settings)
{
	std::unique_ptr<DreamcastCore> core(new DreamcastCore());
	Impl* impl = core->_impl.get();
	impl->Host = host;
	impl->Settings = settings;
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		if(settings.MemoryCards[i].size() == MemoryCardSize) {
			impl->StoredMemoryCards[i] = settings.MemoryCards[i];
		}
	}
	impl->StoredFlash = settings.Flash;

	DreamcastLock lock(impl);
	if(!lock.HasAccess()) {
		host->ProcessLogMessage(true, "Another Dreamcast game is stopped in the debugger.");
		return nullptr;
	}
	if(!InitEngine()) {
		host->ProcessLogMessage(true, "The Dreamcast needs more memory.");
		return nullptr;
	}
	DreamcastVideo::Init();

	if(activeCore) {
		Impl* previous = activeCore;
		previous->Suspend();
		previous->Unload();
	}

	std::vector<std::string> discs = DiscList::GetDiscs(settings.DiscPath);
	if(discs.empty()) {
		return nullptr;
	}
	impl->Disc = DiscList::IsListFile(settings.DiscPath) ? discs[0] : settings.DiscPath;
	bool isDreamcastDisc;
	ReadDiscInfo(impl->Disc, isDreamcastDisc, impl->DiscInfo);
	return impl->Load() ? std::move(core) : nullptr;
}

void DreamcastCore::Impl::ProcessError(const char* action, const std::exception& error)
{
	Error = std::string(action) + error.what();
	Host->ProcessLogMessage(true, Error.c_str());
}

//Turns the console on
bool DreamcastCore::Impl::Load()
{
	EngineHost.Callbacks = Host;
	EngineHost.BiosPath = Settings.Bios == DreamcastBios::BuiltIn ? "" : Settings.BiosPath;
	EngineHost.Time = Settings.Time;
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		EngineHost.MemoryCards[i] = StoredMemoryCards[i];
	}
	EngineHost.Flash = StoredFlash;
	EngineHost.Audio.clear();

	config::Region.setBase((int)Settings.Region);
	config::Broadcast.setBase((int)Settings.Broadcast);
	config::Language.setBase((int)Settings.Language);
	config::Cable.setBase(Settings.Cable == DreamcastCable::Vga ? 0 : (int)Settings.Cable + 1);
	config::UseReios.setBase(Settings.Bios == DreamcastBios::BuiltIn);
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		mapleInputState[i] = MapleInputState();
		config::MapleMainDevices[i].setBase(MDT_None);
		config::MapleExpansionDevices[i][0].setBase(MDT_None);
		config::MapleExpansionDevices[i][1].setBase(MDT_None);
	}
	ApplyVideoSettings();

	activeCore = this;
	Error.clear();
	try {
		settings.content.reset();
		emu.loadGame(Disc.c_str());
		DreamcastInput input;
		std::copy(std::begin(Devices), std::end(Devices), std::begin(input.Ports));
		std::fill(std::begin(Devices), std::end(Devices), DreamcastDeviceInput());
		SelectDevices(input);
		emu.start();
	} catch(const std::exception& ex) {
		ProcessError("The game can't start: ", ex);
		Unload();
		return false;
	}
	RequestFrozenCheck();
	return true;
}

void DreamcastCore::Impl::Unload()
{
	try {
		emu.unloadGame();
	} catch(const std::exception&) {
	}
	EngineHost.Callbacks = nullptr;
	activeCore = nullptr;
}

//Keeps everything that is in the engine, so that another console can use it
void DreamcastCore::Impl::Suspend()
{
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		StoredMemoryCards[i] = ReadMemoryCard(i);
	}
	StoredFlash = ReadFlash();
	WriteState(StoredState);
}

//Puts this console in the engine
bool DreamcastCore::Impl::Activate()
{
	if(activeCore == this) {
		return true;
	}
	if(activeCore) {
		Impl* previous = activeCore;
		previous->Suspend();
		previous->Unload();
	}
	if(!Load()) {
		return false;
	}
	if(!StoredState.empty() && !ReadState(StoredState.data(), (uint32_t)StoredState.size())) {
		Host->ProcessLogMessage(true, "The game can't continue.");
	}
	StoredState.clear();
	StoredState.shrink_to_fit();
	return true;
}

const DreamcastDiscInfo& DreamcastCore::GetDiscInfo()
{
	return _impl->DiscInfo;
}

double DreamcastCore::GetFps()
{
	return DreamcastVideo::GetFps();
}

bool DreamcastCore::IsPal()
{
	return activeCore == _impl.get() && SPG_CONTROL.isPAL();
}

uint64_t DreamcastCore::GetClock()
{
	return activeCore == _impl.get() ? sh4_sched_now64() : 0;
}

void DreamcastCore::GetScreenPosition(uint32_t& line, uint32_t& lineCount)
{
	line = activeCore == _impl.get() ? SPG_STATUS.scanline : 0;
	lineCount = activeCore == _impl.get() ? SPG_LOAD.vcount + 1 : 525;
}

std::string DreamcastCore::GetGraphicsCard()
{
	return DreamcastVideo::GetGraphicsCard();
}

void DreamcastCore::Reset()
{
	DreamcastLock lock(_impl.get());
	if(lock.HasAccess() && _impl->Activate()) {
		for(int i = 0; i < DreamcastInput::PortCount; i++) {
			_impl->StoredMemoryCards[i] = _impl->ReadMemoryCard(i);
		}
		_impl->StoredFlash = _impl->ReadFlash();
		_impl->Settings.Time = DreamcastHost::GetClockSeconds();
		_impl->Unload();
		_impl->Load();
	}
}

//---- Controllers ----

static MapleDeviceType GetEngineDevice(DreamcastDeviceType type)
{
	switch(type) {
		default: return MDT_None;
		case DreamcastDeviceType::Controller: return MDT_SegaController;
		case DreamcastDeviceType::ArcadeStick: return MDT_AsciiStick;
		case DreamcastDeviceType::Mouse: return MDT_Mouse;
		case DreamcastDeviceType::LightGun: return MDT_LightGun;
	}
}

//Returns true when something was connected or disconnected
bool DreamcastCore::Impl::SelectDevices(const DreamcastInput& input)
{
	bool changed = false;
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		const DreamcastDeviceInput& device = input.Ports[i];
		if(device.Type != Devices[i].Type || device.HasMemoryCard != Devices[i].HasMemoryCard || device.HasVibrationPack != Devices[i].HasVibrationPack) {
			changed = true;
		}
	}

	if(changed) {
		for(int i = 0; i < DreamcastInput::PortCount; i++) {
			//The engine reads the contents of the memory cards again when it creates the devices
			EngineHost.MemoryCards[i] = ReadMemoryCard(i);
			StoredMemoryCards[i] = EngineHost.MemoryCards[i];

			const DreamcastDeviceInput& device = input.Ports[i];
			MapleDeviceType type = GetEngineDevice(device.Type);
			int slotCount = maple_getPortCount(type);
			MapleDeviceType slots[2] = { MDT_None, MDT_None };
			if(slotCount > 0) {
				slots[0] = device.HasMemoryCard ? MDT_SegaVMU : MDT_None;
				if(device.HasVibrationPack) {
					slots[slotCount > 1 ? 1 : 0] = slotCount > 1 || !device.HasMemoryCard ? MDT_PurupuruPack : slots[0];
				}
			}
			config::MapleMainDevices[i].setBase(type);
			config::MapleExpansionDevices[i][0].setBase(slots[0]);
			config::MapleExpansionDevices[i][1].setBase(slots[1]);
			vmu_lcd_status[i * 2] = VideoSettings.ShowMemoryCardScreen && slots[0] == MDT_SegaVMU;
			Devices[i] = device;
		}
		mcfg_DestroyDevices();
		mcfg_CreateDevices();
	}
	return changed;
}

void DreamcastCore::Impl::WriteInput(const DreamcastInput& input)
{
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		const DreamcastDeviceInput& device = input.Ports[i];
		MapleInputState& state = mapleInputState[i];
		state.kcode = ~device.Buttons;
		state.fullAxes[PJAI_X1] = device.StickX;
		state.fullAxes[PJAI_Y1] = device.StickY;
		state.halfAxes[PJTI_L] = (u16)(device.LeftTrigger * 257);
		state.halfAxes[PJTI_R] = (u16)(device.RightTrigger * 257);

		if(device.Type == DreamcastDeviceType::Mouse) {
			//Bits of the mouse: 0: third button, 1: right, 2: left, 3: middle (0 = pressed)
			state.mouseButtons = 0xFF;
			state.mouseButtons &= device.Buttons & DreamcastButtons::A ? ~4 : 0xFF;
			state.mouseButtons &= device.Buttons & DreamcastButtons::B ? ~2 : 0xFF;
			state.mouseButtons &= device.Buttons & DreamcastButtons::Start ? ~8 : 0xFF;
			state.relPos.x = device.X;
			state.relPos.y = device.Y;
		} else if(device.Type == DreamcastDeviceType::LightGun) {
			bool outside = device.X < 0 || device.Y < 0 || device.X >= 640 || device.Y >= 480;
			state.absPos.x = outside ? -1 : device.X;
			state.absPos.y = outside ? -1 : device.Y;
			lightgun_params[i].offscreen = outside;
			lightgun_params[i].x = device.X;
			lightgun_params[i].y = device.Y;
		}
	}
}

//---- Frames ----

bool DreamcastCore::RunFrame(const DreamcastInput& input, DreamcastFrame& frame)
{
	DreamcastLock lock(_impl.get());
	if(!lock.HasAccess() || !_impl->Activate() || !_impl->Error.empty()) {
		return false;
	}

	EngineHost.Audio.clear();
	runningCore = _impl.get();
	try {
		_impl->SelectDevices(input);
		_impl->WriteInput(input);
		_impl->ApplyCheats();
		emu.render();
	} catch(const std::exception& ex) {
		_impl->ProcessError("The game has stopped: ", ex);
	}
	runningCore = nullptr;

	DreamcastFrame& last = _impl->LastFrame;
	std::vector<uint32_t>& pixels = _impl->Pixels[_impl->CurrentPicture ^ 1];
	if(DreamcastVideo::GetPicture(pixels, last.Width, last.Height, last.AspectRatio)) {
		_impl->CurrentPicture ^= 1;
		last.Pixels = pixels.data();
	}
	last.Audio = EngineHost.Audio.data();
	last.AudioCount = (int)EngineHost.Audio.size() / 2;
	frame = last;
	return _impl->Error.empty();
}

void DreamcastCore::Impl::ApplyVideoSettings()
{
	config::RenderResolution.setBase(480 * std::clamp(VideoSettings.Scale, 1, 8));
	config::EmulateFramebuffer.setBase(VideoSettings.AccuratePicture);
	config::Widescreen.setBase(VideoSettings.Widescreen);
	config::AnisotropicFiltering.setBase(VideoSettings.AnisotropicFiltering);
	config::TextureFiltering.setBase(VideoSettings.TextureFiltering);
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		vmu_lcd_status[i * 2] = VideoSettings.ShowMemoryCardScreen && config::MapleExpansionDevices[i][0] == MDT_SegaVMU;
	}
	DreamcastVideo::SelectRenderer(VideoSettings.AccurateTransparency);
}

void DreamcastCore::SetVideoSettings(const DreamcastVideoSettings& settings)
{
	if(!(_impl->VideoSettings == settings)) {
		_impl->VideoSettings = settings;
		DreamcastLock lock(_impl.get());
		if(lock.HasAccess() && activeCore == _impl.get()) {
			_impl->ApplyVideoSettings();
		}
	}
}

//---- Discs ----

std::string DreamcastCore::GetDisc()
{
	return _impl->Disc;
}

bool DreamcastCore::Impl::SelectDisc(const std::string& path)
{
	if(path != Disc) {
		try {
			if(path.empty()) {
				emu.openGdrom();
			} else {
				bool isDreamcastDisc = false;
				DreamcastDiscInfo info;
				if(!ReadDiscInfo(path, isDreamcastDisc, info)) {
					return false;
				}
				settings.content.path = path;
				emu.insertGdrom(path);
			}
		} catch(const std::exception&) {
			return false;
		}
		Disc = path;
		ApplyVideoSettings();
	}
	return true;
}

bool DreamcastCore::SetDisc(const std::string& path)
{
	DreamcastLock lock(_impl.get());
	return lock.HasAccess() && _impl->Activate() && _impl->SelectDisc(path);
}

//---- Memory ----

uint8_t* DreamcastCore::GetMemory(DreamcastMemoryId id, uint32_t& size)
{
	size = 0;
	return activeCore == _impl.get() ? GetEngineMemory(id, size) : nullptr;
}

void DreamcastCore::WriteMemory(DreamcastMemoryId id, uint32_t offset, uint8_t value)
{
	uint32_t size;
	uint8_t* memory = GetMemory(id, size);
	if(memory && offset < size) {
		//The engine sees this when there is a program or a texture (see DreamcastHost.cpp)
		memory[offset] = value;
		auto frozen = _impl->Frozen[(int)id].find(offset);
		if(frozen != _impl->Frozen[(int)id].end()) {
			frozen->second = value;
		}
	}
}

//The video memory has two groups of addresses: this is the position of an address of the second one ("32-bit access") in the first
static uint32_t GetVideoRamOffset(uint32_t addr)
{
	constexpr uint32_t bankSize = 0x400000;
	addr &= bankSize * 2 - 1;
	return (addr & 3) | ((addr & (bankSize - 1) & ~3) * 2) | (addr & bankSize ? 4 : 0);
}

DreamcastAddress DreamcastCore::GetAbsoluteAddress(uint32_t addr)
{
	addr &= 0x1FFFFFFF;
	switch(addr >> 26) {
		case 0:
			//Two copies of this area
			addr &= 0x01FFFFFF;
			if(addr < 0x200000) {
				return { (int32_t)addr, DreamcastMemoryId::Bios };
			} else if(addr < 0x220000) {
				return { (int32_t)(addr & 0x1FFFF), DreamcastMemoryId::Flash };
			} else if(addr >= 0x800000 && addr < 0x1000000) {
				return { (int32_t)(addr & 0x1FFFFF), DreamcastMemoryId::SoundRam };
			}
			break;

		case 1: return { (int32_t)(addr & 0x1000000 ? GetVideoRamOffset(addr) : addr & 0x7FFFFF), DreamcastMemoryId::VideoRam };
		case 3: return { (int32_t)(addr & 0xFFFFFF), DreamcastMemoryId::WorkRam };
	}
	return {};
}

int64_t DreamcastCore::GetRelativeAddress(DreamcastAddress address)
{
	if(address.Offset >= 0) {
		switch(address.Memory) {
			case DreamcastMemoryId::WorkRam: return 0x0C000000 + (address.Offset & 0xFFFFFF);
			case DreamcastMemoryId::VideoRam: return 0x04000000 + (address.Offset & 0x7FFFFF);
			case DreamcastMemoryId::SoundRam: return 0x00800000 + (address.Offset & 0x1FFFFF);
			case DreamcastMemoryId::Bios: return address.Offset & 0x1FFFFF;
			case DreamcastMemoryId::Flash: return 0x00200000 + (address.Offset & 0x1FFFF);
			default: break;
		}
	}
	return -1;
}

void DreamcastCore::Impl::RequestFrozenCheck()
{
	hasFrozenBytes = false;
	for(auto& frozen : Frozen) {
		hasFrozenBytes |= !frozen.empty();
	}
	sh4_sched_request(frozenCheckId, hasFrozenBytes ? SH4_TIMESLICE : -1);
}

void DreamcastCore::SetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool frozen)
{
	DreamcastLock lock(_impl.get());
	uint32_t size;
	uint8_t* memory = GetMemory(id, size);
	if(lock.HasAccess() && memory) {
		for(uint32_t i = offset; i < offset + count && i < size; i++) {
			if(frozen) {
				_impl->Frozen[(int)id][i] = memory[i];
			} else {
				_impl->Frozen[(int)id].erase(i);
			}
		}
		_impl->RequestFrozenCheck();
	}
}

void DreamcastCore::GetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	memset(out, 0, count * sizeof(bool));
	std::map<uint32_t, uint8_t>& frozen = _impl->Frozen[(int)id];
	for(auto it = frozen.lower_bound(offset); it != frozen.end() && it->first < offset + count; ++it) {
		out[it->first - offset] = true;
	}
}

//---- Saved data ----

std::vector<uint8_t> DreamcastCore::Impl::ReadMemoryCard(int port)
{
	if(activeCore == this) {
		std::shared_ptr<const maple_device> device = MapleDevices[port][0];
		size_t size = 0;
		const uint8_t* data = device && MapleDevices[port][0]->get_device_type() == MDT_SegaVMU ? (const uint8_t*)device->getData(size) : nullptr;
		if(data && size == MemoryCardSize) {
			return std::vector<uint8_t>(data, data + size);
		}
	}
	return StoredMemoryCards[port];
}

std::vector<uint8_t> DreamcastCore::GetMemoryCard(int port)
{
	DreamcastLock lock(_impl.get());
	return lock.HasAccess() ? _impl->ReadMemoryCard(port) : std::vector<uint8_t>();
}

std::vector<uint8_t> DreamcastCore::Impl::ReadFlash()
{
	uint32_t size;
	const uint8_t* data = activeCore == this ? GetEngineMemory(DreamcastMemoryId::Flash, size) : nullptr;
	return data ? std::vector<uint8_t>(data, data + size) : StoredFlash;
}

std::vector<uint8_t> DreamcastCore::GetFlash()
{
	return _impl->ReadFlash();
}

//---- Cheats ----

void DreamcastCore::SetCheats(const std::vector<Cheat>& cheats)
{
	DreamcastLock lock(_impl.get());
	_impl->Cheats = cheats;
}

void DreamcastCore::Impl::ApplyCheats()
{
	bool isUsed = true;
	for(const Cheat& cheat : Cheats) {
		DreamcastAddress address = GetAbsoluteAddress(cheat.Address);
		uint32_t size = 0;
		uint8_t* memory = address.Offset >= 0 && address.Memory != DreamcastMemoryId::Bios ? GetEngineMemory(address.Memory, size) : nullptr;
		bool isValid = memory && (uint32_t)address.Offset + cheat.Size <= size;
		if(!isUsed) {
			//The value before it was a condition
			isUsed = cheat.Type == Cheat::Condition::None;
		} else if(cheat.Type == Cheat::Condition::None) {
			if(isValid && memcmp(memory + address.Offset, &cheat.Value, cheat.Size) != 0) {
				memcpy(memory + address.Offset, &cheat.Value, cheat.Size);
			}
		} else {
			uint32_t value = 0;
			if(isValid) {
				memcpy(&value, memory + address.Offset, cheat.Size);
			}
			switch(cheat.Type) {
				case Cheat::Condition::None: break;
				case Cheat::Condition::Equal: isUsed = value == cheat.Value; break;
				case Cheat::Condition::NotEqual: isUsed = value != cheat.Value; break;
				case Cheat::Condition::Greater: isUsed = value > cheat.Value; break;
				case Cheat::Condition::Less: isUsed = value < cheat.Value; break;
			}
		}
	}
}

//---- States: a header with what isn't in the engine's state, then the engine's state ----

static constexpr uint32_t StateVersion = 1;

bool DreamcastCore::Impl::WriteState(std::vector<uint8_t>& out)
{
	std::string discName = GetFileName(Disc);
	out.clear();
	auto write = [&](uint64_t value, int size) {
		for(int i = 0; i < size; i++) {
			out.push_back((uint8_t)(value >> (i * 8)));
		}
	};

	try {
		Serializer counter;
		dc_serialize(counter);
		uint32_t size = (uint32_t)counter.size();

		out.reserve(size + 512);
		write(StateVersion, 4);
		for(DreamcastDeviceInput& device : Devices) {
			write((uint64_t)device.Type, 1);
			write((device.HasMemoryCard ? 1 : 0) | (device.HasVibrationPack ? 2 : 0), 1);
		}
		write(EngineHost.Time, 4);
		write(discName.size(), 2);
		out.insert(out.end(), discName.begin(), discName.end());
		write(size, 4);

		size_t position = out.size();
		out.resize(position + size);
		Serializer serializer(out.data() + position, size);
		dc_serialize(serializer);
	} catch(const std::exception& ex) {
		std::string message = std::string("The state can't be saved: ") + ex.what();
		Host->ProcessLogMessage(true, message.c_str());
		out.clear();
		return false;
	}
	return true;
}

std::string DreamcastCore::Impl::FindDisc(const std::string& name)
{
	if(name.empty() || GetFileName(Disc) == name) {
		return name.empty() ? "" : Disc;
	}
	for(const std::string& disc : DiscList::GetDiscs(Settings.DiscPath)) {
		if(GetFileName(disc) == name) {
			return disc;
		}
	}
	auto path = (std::filesystem::u8path(Settings.DiscPath).parent_path() / std::filesystem::u8path(name)).u8string();
	return std::string(path.begin(), path.end());
}

bool DreamcastCore::Impl::ReadState(const uint8_t* data, uint32_t size)
{
	const uint8_t* end = data + size;
	bool isValid = true;
	auto read = [&](int count) {
		uint64_t value = 0;
		if(end - data < count) {
			isValid = false;
			return value;
		}
		for(int i = 0; i < count; i++) {
			value |= (uint64_t)*(data++) << (i * 8);
		}
		return value;
	};

	uint32_t version = (uint32_t)read(4);
	if(version == 0 || version > StateVersion) {
		return false;
	}
	DreamcastInput input;
	for(DreamcastDeviceInput& device : input.Ports) {
		device.Type = (DreamcastDeviceType)std::min<uint64_t>(read(1), (uint64_t)DreamcastDeviceType::LightGun);
		uint8_t slots = (uint8_t)read(1);
		device.HasMemoryCard = (slots & 1) != 0;
		device.HasVibrationPack = (slots & 2) != 0;
	}
	uint32_t time = (uint32_t)read(4);
	uint32_t nameSize = (uint32_t)read(2);
	if(!isValid || (uint32_t)(end - data) < nameSize) {
		return false;
	}
	std::string discName((const char*)data, nameSize);
	data += nameSize;
	uint32_t stateSize = (uint32_t)read(4);
	if(!isValid || (uint32_t)(end - data) != stateSize) {
		return false;
	}

	if(!SelectDisc(FindDisc(discName))) {
		std::string message = "Disc not found: " + discName;
		Host->ProcessLogMessage(true, message.c_str());
	}

	try {
		//The engine only loads the state of a device when it's connected
		SelectDevices(input);
		Deserializer deserializer(data, stateSize);
		emu.loadstate(deserializer);
		EngineHost.Time = time;
		Error.clear();
	} catch(const std::exception& ex) {
		ProcessError("The state can't be loaded: ", ex);
		return false;
	}
	RequestFrozenCheck();
	return true;
}

bool DreamcastCore::SaveState(std::vector<uint8_t>& out)
{
	DreamcastLock lock(_impl.get());
	if(activeCore == _impl.get()) {
		return lock.HasAccess() && _impl->WriteState(out);
	}
	out = _impl->StoredState;
	return true;
}

bool DreamcastCore::LoadState(const uint8_t* data, uint32_t size)
{
	DreamcastLock lock(_impl.get());
	return lock.HasAccess() && _impl->Activate() && _impl->ReadState(data, size);
}
