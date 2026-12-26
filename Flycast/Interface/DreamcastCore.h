#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

//The only door between MesenCE and Flycast's engine (../src). Its headers aren't used here: they need other compiler options.

enum class DreamcastMemoryId : uint8_t
{
	None,
	WorkRam, //16 MB
	VideoRam, //8 MB
	SoundRam, //2 MB
	Bios, //2 MB
	Flash, //128 KB: the console's settings
	Count
};

struct DreamcastAddress
{
	int32_t Offset = -1;
	DreamcastMemoryId Memory = DreamcastMemoryId::None;
};

enum class DreamcastRegion : uint8_t
{
	Japan,
	America,
	Europe,
	Auto //The one of the disc
};

enum class DreamcastBroadcast : uint8_t
{
	Ntsc,
	Pal,
	PalM,
	PalN,
	Auto //The one of the region
};

enum class DreamcastLanguage : uint8_t
{
	Japanese,
	English,
	German,
	French,
	Spanish,
	Italian
};

enum class DreamcastCable : uint8_t
{
	Vga,
	Rgb,
	Composite
};

enum class DreamcastBios : uint8_t
{
	Auto, //The console's BIOS when its file is there
	BuiltIn, //The engine's own one: no file needed
	Console
};

struct DreamcastSettings
{
	std::string DiscPath; //UTF-8
	std::string BiosPath; //UTF-8, empty when there is no file
	DreamcastRegion Region = DreamcastRegion::Auto;
	DreamcastBroadcast Broadcast = DreamcastBroadcast::Auto;
	DreamcastLanguage Language = DreamcastLanguage::English;
	DreamcastCable Cable = DreamcastCable::Composite;
	DreamcastBios Bios = DreamcastBios::Auto;
	uint32_t Time = 1577836800; //Seconds since 1970, without time zone

	//Saved data, empty when there isn't any (see GetMemoryCard and GetFlash)
	std::vector<uint8_t> MemoryCards[4];
	std::vector<uint8_t> Flash;
};

struct DreamcastVideoSettings
{
	int Scale = 1; //1: 640x480, 2: 1280x960...
	bool AccurateTransparency = false; //For each pixel instead of each triangle (slower)
	bool AccuratePicture = false; //The complete emulation of the picture memory (slower, always 640x480)
	bool Widescreen = false; //16:9: shows more of the 3D scenes
	int AnisotropicFiltering = 1;
	int TextureFiltering = 0; //0: like the game, 1: sharp, 2: smooth
	bool ShowMemoryCardScreen = false;

	bool operator==(const DreamcastVideoSettings& o) const
	{
		return (
			Scale == o.Scale && AccurateTransparency == o.AccurateTransparency && AccuratePicture == o.AccuratePicture && Widescreen == o.Widescreen &&
			AnisotropicFiltering == o.AnisotropicFiltering && TextureFiltering == o.TextureFiltering && ShowMemoryCardScreen == o.ShowMemoryCardScreen);
	}
};

struct DreamcastDiscInfo
{
	std::string ProductId;
	std::string Title;
	std::string Areas; //Letters of the regions: J, U, E
	int DiscNumber = 1;
	int DiscCount = 1;
};

enum class DreamcastDeviceType : uint8_t
{
	None,
	Controller,
	ArcadeStick,
	Mouse,
	LightGun
};

//Bits of the controllers (1 = pressed)
namespace DreamcastButtons
{
	enum DreamcastButtons : uint32_t
	{
		C = 1 << 0,
		B = 1 << 1,
		A = 1 << 2,
		Start = 1 << 3,
		Up = 1 << 4,
		Down = 1 << 5,
		Left = 1 << 6,
		Right = 1 << 7,
		Z = 1 << 8,
		Y = 1 << 9,
		X = 1 << 10
	};
}

struct DreamcastDeviceInput
{
	DreamcastDeviceType Type = DreamcastDeviceType::None;

	//What is in the two slots of the controller
	bool HasMemoryCard = true;
	bool HasVibrationPack = false;

	//Controllers: DreamcastButtons. Mouse: A (left), B (right), Start (middle). Gun: A (trigger), B, Start.
	uint32_t Buttons = 0;

	//Controller: -32768 to 32767, and 0 to 255
	int16_t StickX = 0;
	int16_t StickY = 0;
	uint8_t LeftTrigger = 0;
	uint8_t RightTrigger = 0;

	//Mouse: movement. Gun: position on the picture (640x480), negative outside of it
	int16_t X = 0;
	int16_t Y = 0;
};

struct DreamcastInput
{
	static constexpr int PortCount = 4;
	DreamcastDeviceInput Ports[PortCount];
};

struct DreamcastFrame
{
	const uint32_t* Pixels = nullptr; //$00RRGGBB
	int Width = 640;
	int Height = 480;
	double AspectRatio = 4.0 / 3;

	const int16_t* Audio = nullptr;
	int AudioCount = 0; //pairs of samples
};

//What the engine calls
class IDreamcastCoreHost
{
public:
	virtual ~IDreamcastCoreHost() = default;

	virtual void ProcessLogMessage(bool isError, const char* message) = 0;

	//Power: 0 to 1
	virtual void ProcessVibration(int port, float power, uint32_t milliseconds) = 0;
};

//A Dreamcast. The engine only has one console, but MesenCE needs several objects at the same time (when it changes the game, the
//history viewer...): the state of those that aren't in use is kept in memory.
class DreamcastCore
{
public:
	struct Impl;

private:
	std::unique_ptr<Impl> _impl;

	DreamcastCore();

public:
	static constexpr uint32_t AudioRate = 44100;
	static constexpr uint32_t ClockRate = 200000000;
	static constexpr uint32_t MemoryCardSize = 128 * 1024;

	~DreamcastCore();

	//Returns false when the file can't be opened. Lists of discs (.m3u): the first one.
	static bool ReadDiscInfo(const std::string& path, bool& isDreamcastDisc, DreamcastDiscInfo& info);

	//Returns null when the game can't be loaded
	static std::unique_ptr<DreamcastCore> Create(IDreamcastCoreHost* host, const DreamcastSettings& settings);

	const DreamcastDiscInfo& GetDiscInfo();

	double GetFps();
	bool IsPal();

	//Number of clocks since the start
	uint64_t GetClock();

	//Line of the picture that is being drawn, and number of lines
	void GetScreenPosition(uint32_t& line, uint32_t& lineCount);

	//Name of the graphics card, empty when there is no picture because DirectX 11 (OpenGL on Linux) doesn't work
	static std::string GetGraphicsCard();

	//Turns the console off and on again
	void Reset();

	//Returns false when the frame couldn't run (the engine is used by another console, or an error in the engine)
	bool RunFrame(const DreamcastInput& input, DreamcastFrame& frame);

	void SetVideoSettings(const DreamcastVideoSettings& settings);

	//Path of the disc in the drive, empty when it's open
	std::string GetDisc();
	//Opens the drive when the path is empty. Returns false when the disc can't be opened.
	bool SetDisc(const std::string& path);

	uint8_t* GetMemory(DreamcastMemoryId id, uint32_t& size);
	void WriteMemory(DreamcastMemoryId id, uint32_t offset, uint8_t value);

	//Addresses of the SH-4: only their 29 lower bits are used
	static DreamcastAddress GetAbsoluteAddress(uint32_t addr);
	static int64_t GetRelativeAddress(DreamcastAddress address);

	//Frozen bytes: their value is written again after a few instructions when the game changes it
	void SetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool frozen);
	void GetFrozen(DreamcastMemoryId id, uint32_t offset, uint32_t count, bool* out);

	//Contents of the memory card (VMU) in the first slot of a controller: 128 KB, or empty when it was never used
	std::vector<uint8_t> GetMemoryCard(int port);
	//The console's settings
	std::vector<uint8_t> GetFlash();

	//Values that are written at each frame. Conditions: the next cheat is only used when the condition is true
	struct Cheat
	{
		enum class Condition : uint8_t { None, Equal, NotEqual, Greater, Less };

		uint32_t Address;
		uint32_t Value;
		uint8_t Size; //1, 2 or 4 bytes
		Condition Type;
	};
	void SetCheats(const std::vector<Cheat>& cheats);

	bool SaveState(std::vector<uint8_t>& out);
	bool LoadState(const uint8_t* data, uint32_t size);
};
