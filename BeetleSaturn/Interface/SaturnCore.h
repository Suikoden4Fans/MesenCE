#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//The only door between MesenCE and Beetle Saturn's engine (../src). Its headers aren't used here: they are C code that needs
//other compiler options.

enum class SaturnMemoryId : uint8_t
{
	None,
	WorkRamHigh, //1 MB
	WorkRamLow, //1 MB
	Vdp1Ram, //512 KB
	Vdp1FrameBuffer, //2x 256 KB
	Vdp2Ram, //512 KB
	ColorRam, //4 KB
	SoundRam, //512 KB
	BackupRam, //32 KB
	CartRam, //Backup memory (512 KB) or extended RAM (1 or 4 MB)
	Bios,
	Count
};

struct SaturnAddress
{
	int32_t Offset = -1;
	SaturnMemoryId Memory = SaturnMemoryId::None;
};

//The console's region codes
enum class SaturnRegion : uint8_t
{
	Auto = 0,
	Japan = 1,
	AsiaNtsc = 2,
	NorthAmerica = 4,
	LatinAmericaNtsc = 5,
	Korea = 6,
	AsiaPal = 10,
	Europe = 12,
	LatinAmericaPal = 13
};

enum class SaturnCartridgeType : uint8_t
{
	Auto, //The one that the game needs, a backup memory for the others
	None,
	BackupRam,
	Ram1M,
	Ram4M,
	Rom //King of Fighters '95 or Ultraman
};

enum class SaturnCacheMode : uint8_t
{
	Auto, //The one that the game needs
	Fast, //Only the data
	Accurate //Data and instructions
};

enum class SaturnLanguage : uint8_t
{
	English,
	German,
	French,
	Spanish,
	Italian,
	Japanese
};

enum class SaturnDeinterlaceMode : uint8_t
{
	Weave, //Both halves of the picture together
	Bob, //One half at a time
	Blend, //Weave for what doesn't move, bob for the rest
	Progressive //Draw twice as many lines
};

struct SaturnDateTime
{
	int Year = 2000;
	int Month = 1;
	int Day = 1;
	int Hour = 0;
	int Minute = 0;
	int Second = 0;
};

struct SaturnSettings
{
	std::string DiscPath; //UTF-8
	std::string FirmwareFolder; //UTF-8
	SaturnRegion Region = SaturnRegion::Auto;
	SaturnCartridgeType Cartridge = SaturnCartridgeType::Auto;
	SaturnCacheMode CacheMode = SaturnCacheMode::Auto;
	SaturnLanguage Language = SaturnLanguage::English;
	SaturnDateTime DateTime;
	bool Multitap[2] = {};
};

struct SaturnDiscInfo
{
	std::string ProductId;
	std::string Title;
	std::string Areas; //Letters of the regions: J, T, U, E...
	SaturnRegion Region = SaturnRegion::NorthAmerica;
};

enum class SaturnDeviceType : uint8_t
{
	None,
	ControlPad,
	AnalogPad,
	Mouse,
	LightGun
};

//Bits of the control pads (1 = pressed)
namespace SaturnButtons
{
	enum SaturnButtons : uint32_t
	{
		Z = 1 << 0,
		Y = 1 << 1,
		X = 1 << 2,
		R = 1 << 3,
		Up = 1 << 4,
		Down = 1 << 5,
		Left = 1 << 6,
		Right = 1 << 7,
		B = 1 << 8,
		C = 1 << 9,
		A = 1 << 10,
		Start = 1 << 11,
		L = 1 << 15
	};
}

struct SaturnDeviceInput
{
	SaturnDeviceType Type = SaturnDeviceType::None;

	//Control pads: SaturnButtons. Mouse: A (left), B (right), C (middle), Start. Gun: A (trigger), Start.
	uint32_t Buttons = 0;

	//Analog pad: position of the stick, 0 to 65535 (32768: center). Mouse: movement. Gun: position on the picture.
	int32_t X = 0;
	int32_t Y = 0;

	//Gun: size of the picture. Offscreen: the gun doesn't point to the picture (reload)
	int32_t PictureWidth = 1;
	int32_t PictureHeight = 1;
	bool Offscreen = false;
};

struct SaturnInput
{
	static constexpr int DeviceCount = 12; //0 to 5: first port, 6 to 11: second port. Only 0 and 6 without multitaps.
	SaturnDeviceInput Devices[DeviceCount];
	bool ResetButton = false;
};

struct SaturnFrame
{
	const uint32_t* Pixels = nullptr; //$00RRGGBB
	int Pitch = 0; //in pixels
	int Width = 320; //320, 352, 640 or 704
	int Height = 224; //224, 240 or 256, twice as much when it's interlaced
	bool Interlaced = false;
	const int32_t* LineWidths = nullptr;

	const int16_t* Audio = nullptr;
	int AudioCount = 0; //pairs of samples

	//Pixels of a line. The lines can have different widths.
	const uint32_t* GetLine(int y, int& width) const
	{
		//The engine adds borders to the modes with 320 and 640 pixels: 330 and 660
		int border = LineWidths[y] % 330 == 0 ? LineWidths[y] / 66 : 0;
		width = LineWidths[y] - border * 2;
		return Pixels + y * Pitch + border;
	}
};

//What the engine calls
class ISaturnCoreHost
{
public:
	virtual ~ISaturnCoreHost() = default;

	//The memories aren't at the same place anymore
	virtual void ProcessMemoryMoved() = 0;
	virtual void ProcessLogMessage(bool isError, const char* message) = 0;
};

//A Saturn. The engine only has one console, but MesenCE needs several objects at the same time (when it changes the game, the
//history viewer...): the state of those that aren't in use is kept in memory.
class SaturnCore
{
public:
	struct Impl;

private:
	std::unique_ptr<Impl> _impl;

	SaturnCore();

public:
	static constexpr int MaxWidth = 704;
	static constexpr int MaxHeight = 576;
	static constexpr uint32_t AudioRate = 44100;

	~SaturnCore();

	//Returns false when the file can't be opened. Lists of discs (.m3u): the first one.
	static bool ReadDiscInfo(const std::string& path, bool& isSaturnDisc, SaturnDiscInfo& info);

	//Files of all the discs of a game: the contents of a .m3u file, or the files with the same name (Disc 1, Disc 2...)
	static std::vector<std::string> GetDiscList(const std::string& path);

	//Names of the BIOS file for a region, and of the cartridge that a game needs (or an empty string)
	static const char* GetBiosName(SaturnRegion region);
	static const char* GetCartridgeRomName(const SaturnDiscInfo& info);

	//Returns null when the game can't be loaded
	static std::unique_ptr<SaturnCore> Create(ISaturnCoreHost* host, const SaturnSettings& settings);

	bool IsPal();
	double GetFps();

	//Speed of the master clock, and number of clocks since the start
	uint32_t GetClockRate();
	uint64_t GetClock();

	const SaturnDiscInfo& GetDiscInfo();

	//Like the console's reset button, but without asking the game
	void Reset();

	//Returns false when the frame couldn't run (the engine is used by another console that is stopped in the middle of a frame)
	bool RunFrame(const SaturnInput& input, SaturnFrame& frame);

	void SetVideoOptions(SaturnDeinterlaceMode deinterlaceMode, bool blendHorizontally, bool transparentMeshes);

	//Path of the disc in the drive, empty when it's open
	std::string GetDisc();
	//Opens the drive when the path is empty. Returns false when the disc can't be opened.
	bool SetDisc(const std::string& path);

	//swapped: the 2 bytes of each 16-bit word are in the opposite order (offset ^ 1)
	uint8_t* GetMemory(SaturnMemoryId id, uint32_t& size, bool& swapped);
	uint8_t ReadMemory(SaturnMemoryId id, uint32_t offset);
	void WriteMemory(SaturnMemoryId id, uint32_t offset, uint8_t value);

	SaturnAddress GetAbsoluteAddress(uint32_t addr);
	int64_t GetRelativeAddress(SaturnAddress address);

	//Frozen bytes keep their value, whatever writes to them
	void SetFrozen(SaturnMemoryId id, uint32_t offset, uint32_t count, bool frozen);
	void GetFrozen(SaturnMemoryId id, uint32_t offset, uint32_t count, bool* out);

	//Backup memory of the console (32 KB), and of the cartridge (empty when there is none)
	std::vector<uint8_t> GetBackupRam();
	std::vector<uint8_t> GetCartBackupRam();
	void SetBackupRam(const std::vector<uint8_t>& data);
	void SetCartBackupRam(const std::vector<uint8_t>& data);
	//True when the game wrote to them since the last call
	bool WasBackupRamWritten();

	//Values that are written at each frame. Conditions: the next cheat is only used when the memory has this value
	struct Cheat
	{
		uint32_t Address;
		uint32_t Value;
		uint8_t Size; //1, 2 or 4 bytes
		bool IsCondition;
	};
	void SetCheats(const std::vector<Cheat>& cheats);

	void SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
};
