// check.cpp - Dreamcast regression checks (mise run test:dreamcast)
//
// dreamcast-check programs DIR EXPECTED [--record]
//   Runs every program and disc listed in EXPECTED and compares what it stored (RAM), played (sound) and showed (picture) with the
//   values in the list: normally, and with the memory viewer. The graphics card draws the pictures: small differences are allowed.
//   --record writes a new list from the files in DIR.
//
// dreamcast-check features DIR [PART...]
//   Controllers, memory cards, clock, cheats, frozen memory, memory viewer, files, discs, save states, several consoles, and a game that
//   runs in its own thread.
//   Only runs the given parts: input, cards, cheats, freeze, memory, files, discs, states, thread, video.
//
// The programs and the discs are those of tests/Dreamcast (programs.zip). They don't need a BIOS.

#include "pch.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <thread>
#include <unistd.h>
#define private public
#define protected public
#include "Shared/Emulator.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Video/VideoDecoder.h"
#include "Dreamcast/DreamcastConsole.h"
#undef private
#undef protected
#include "Dreamcast/Input/DreamcastController.h"
#include "Dreamcast/Input/DreamcastLightGun.h"
#include "Dreamcast/Input/DreamcastMouse.h"
#include "Dreamcast/DreamcastControlManager.h"
#include "Debugger/Debugger.h"
#include "Debugger/IDebugger.h"
#include "Debugger/MemoryDumper.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/BatteryManager.h"
#include "Shared/CheatManager.h"
#include "Shared/EmuSettings.h"
#include "Shared/Interfaces/IAudioProvider.h"
#include "Shared/Interfaces/IInputProvider.h"
#include "Shared/Interfaces/IKeyManager.h"
#include "Shared/KeyManager.h"
#include "Shared/MessageManager.h"
#include "Shared/NotificationManager.h"
#include "Shared/RewindManager.h"
#include "Shared/SaveStateManager.h"
#include "Utilities/CRC32.h"
#include "Utilities/FolderUtilities.h"
#include "Utilities/HexUtilities.h"
#include "Utilities/Serializer.h"
#include "Utilities/VirtualFile.h"

namespace fs = std::filesystem;

static vector<char> ReadFile(fs::path path)
{
	std::ifstream file(path, std::ios::binary);
	return vector<char>((std::istreambuf_iterator<char>(file)), {});
}

static void WriteFile(fs::path path, const vector<char>& data)
{
	std::ofstream file(path, std::ios::binary);
	file.write(data.data(), data.size());
}

class TestConsole
{
private:
	static inline vector<EmuSettings*> _settings;

public:
	Emulator Emu;
	DreamcastConsole* Console = nullptr;

	TestConsole()
	{
		EmuSettings* settings = Emu.GetSettings();
		settings->SetFlag(EmulationFlags::TestMode);
		settings->SetFlag(EmulationFlags::MaximumSpeed);
		settings->GetPreferences().RewindBufferSize = 0;
		settings->GetPreferences().AutoSaveStateDelay = 0;
		settings->GetAudioConfig().DisableDynamicSampleRate = true;
		settings->GetAudioConfig().SampleRate = DreamcastCore::AudioRate; //The sound isn't converted

		GetConfig().Port1.Type = ControllerType::DreamcastController;

		Emu.Initialize(false);
		_settings.push_back(settings);
		KeyManager::SetSettings(settings);
		Emu._isRunAheadFrame = true;
	}

	~TestConsole()
	{
		Emu.Release();

		//The key manager only knows the settings of one emulator: they must still exist when another console of this test is used
		_settings.erase(std::find(_settings.begin(), _settings.end(), Emu.GetSettings()));
		if(!_settings.empty()) {
			KeyManager::SetSettings(_settings.back());
		}
	}

	DreamcastConfig& GetConfig() { return Emu.GetSettings()->GetDreamcastConfig(); }

	bool Load(fs::path path, bool startThread = false)
	{
		Console = nullptr;
		if(!Emu.LoadRom(VirtualFile(path.string()), VirtualFile(), startThread) || Emu.GetConsoleType() != ConsoleType::Dreamcast) {
			return false;
		}
		Console = (DreamcastConsole*)Emu.GetConsoleUnsafe();
		return true;
	}

	void Run(int frames = 3)
	{
		for(int i = 0; i < frames; i++) {
			Console->RunFrame();
		}
	}

	uint8_t Read8(MemoryType type, uint32_t offset) { return ((uint8_t*)Emu.GetMemory(type).Memory)[offset]; }
	uint32_t Read32(MemoryType type, uint32_t offset) { return Read8(type, offset) | (Read8(type, offset + 1) << 8) | (Read8(type, offset + 2) << 16) | (Read8(type, offset + 3) << 24); }

	//Where the programs store their results (RESULTS in tests/Dreamcast/src/main.c)
	uint32_t GetResult(int index) { return Read32(MemoryType::DreamcastWorkRam, 0x200000 + index * 4); }

	bool RunUntilResult(int index, uint32_t value, int maxFrames)
	{
		for(int i = 0; i < maxFrames && GetResult(index) != value; i++) {
			Run(1);
		}
		return GetResult(index) == value;
	}

	Debugger* InitDebugger()
	{
		Emu.InitDebugger();
		return Emu.InternalGetDebugger();
	}

	vector<uint32_t> GetPicture()
	{
		PpuFrameInfo frame = Console->GetPpuFrame();
		uint32_t* pixels = (uint32_t*)frame.FrameBuffer;
		return vector<uint32_t>(pixels, pixels + frame.Width * frame.Height);
	}
};

//Uses the controllers instead of the player
class TestInput final : public IInputProvider
{
public:
	uint32_t Buttons[4] = {}; //Bits: the "Buttons" of the devices
	int Analog[4][DreamcastController::AnalogInput::Count] = {};
	MousePosition Position = {};
	MouseMovement Movement = {};

	bool SetInput(BaseControlDevice* device) override
	{
		uint8_t port = device->GetPort();
		for(int i = 0; i <= DreamcastController::Buttons::C; i++) {
			if(Buttons[port] & (1 << i)) {
				device->SetBit(i);
			}
		}
		switch(device->GetControllerType()) {
			default: break;
			case ControllerType::DreamcastLightGun: device->SetCoordinates(Position); break;
			case ControllerType::DreamcastMouse: device->SetMovement(Movement); break;
			case ControllerType::DreamcastController:
				for(int i = 0; i < DreamcastController::AnalogInput::Count; i++) {
					((DreamcastController*)device)->SetAnalogValue((DreamcastController::AnalogInput)i, Analog[port][i]);
				}
				break;
		}
		return true;
	}
};

class SoundRecorder final : public IAudioProvider
{
public:
	vector<int16_t> Samples;
	uint32_t SampleRate = 0;

	void MixAudio(int16_t* out, uint32_t sampleCount, uint32_t sampleRate) override
	{
		Samples.insert(Samples.end(), out, out + sampleCount * 2);
		SampleRate = sampleRate;
	}

	//Number of times per second that the signal goes above 0. Channel: 0 (left) or 1
	double GetFrequency(int channel)
	{
		int crossings = 0;
		for(size_t i = channel + 2; i < Samples.size(); i += 2) {
			crossings += Samples[i - 2] <= 0 && Samples[i] > 0 ? 1 : 0;
		}
		return Samples.empty() ? 0 : crossings / ((double)Samples.size() / 2 / SampleRate);
	}

	int GetVolume(int channel)
	{
		int volume = 0;
		for(size_t i = channel; i < Samples.size(); i += 2) {
			volume = std::max(volume, std::abs((int)Samples[i]));
		}
		return volume;
	}
};

template<typename T>
static uint32_t GetChecksum(const vector<T>& data)
{
	return CRC32::GetCRC((uint8_t*)data.data(), data.size() * sizeof(T));
}

struct ProgramResult
{
	static constexpr int Columns = 20;
	static constexpr int Rows = 15;

	uint32_t Ram = 0;
	uint32_t Sound = 0;
	vector<uint8_t> Picture; //Average colors of the parts of the last picture

	string ToString() const
	{
		std::ostringstream out;
		out << " " << HexUtilities::ToHex32(Ram) << " " << HexUtilities::ToHex32(Sound) << " ";
		for(uint8_t value : Picture) {
			out << HexUtilities::ToHex(value);
		}
		return out.str();
	}

	static ProgramResult FromString(string text)
	{
		ProgramResult result;
		std::istringstream in(text);
		string ram, sound, picture;
		in >> ram >> sound >> picture;
		result.Ram = HexUtilities::FromHex(ram);
		result.Sound = HexUtilities::FromHex(sound);
		for(size_t i = 0; i + 1 < picture.size(); i += 2) {
			result.Picture.push_back((uint8_t)HexUtilities::FromHex(picture.substr(i, 2)));
		}
		return result;
	}

	string GetDifferences(const ProgramResult& expected) const
	{
		string text;
		if(Ram != expected.Ram) {
			text += " RAM";
		}
		if(Sound != expected.Sound) {
			text += " sound";
		}
		int difference = Picture.size() == expected.Picture.size() ? 0 : 255;
		for(size_t i = 0; i < Picture.size() && difference < 255; i++) {
			difference = std::max(difference, std::abs(Picture[i] - expected.Picture[i]));
		}
		if(difference > 6) {
			text += " picture (" + std::to_string(difference) + ")";
		}
		return text;
	}
};

static vector<uint8_t> GetSmallPicture(TestConsole& test)
{
	PpuFrameInfo frame = test.Console->GetPpuFrame();
	uint32_t* pixels = (uint32_t*)frame.FrameBuffer;
	vector<uint8_t> result;
	for(int row = 0; row < ProgramResult::Rows; row++) {
		for(int column = 0; column < ProgramResult::Columns; column++) {
			uint32_t sums[3] = {};
			uint32_t count = 0;
			for(uint32_t y = row * frame.Height / ProgramResult::Rows; y < (row + 1) * frame.Height / ProgramResult::Rows; y++) {
				for(uint32_t x = column * frame.Width / ProgramResult::Columns; x < (column + 1) * frame.Width / ProgramResult::Columns; x++) {
					uint32_t pixel = pixels[y * frame.Width + x];
					sums[0] += (pixel >> 16) & 0xFF;
					sums[1] += (pixel >> 8) & 0xFF;
					sums[2] += pixel & 0xFF;
					count++;
				}
			}
			for(uint32_t sum : sums) {
				result.push_back((uint8_t)(sum / std::max(count, 1u)));
			}
		}
	}
	return result;
}

static bool RunProgram(fs::path path, ProgramResult& result, bool useMemoryViewer)
{
	//The programs start without saved data
	fs::remove_all(FolderUtilities::GetSaveFolder());

	TestConsole test;
	for(ControllerConfig* port : { &test.GetConfig().Port2, &test.GetConfig().Port3 }) {
		port->Type = ControllerType::DreamcastController;
	}
	if(!test.Load(path)) {
		return false;
	}
	if(useMemoryViewer) {
		test.InitDebugger();
	}

	TestInput input;
	SoundRecorder sound;
	test.Emu.RegisterInputProvider(&input);
	test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);

	vector<uint32_t> ram;
	for(uint32_t i = 0; i < 90; i++) {
		for(int port = 0; port < 3; port++) {
			input.Buttons[port] = 1 << (i / (4 + port) % 9);
			input.Analog[port][DreamcastController::AnalogInput::StickX] = (int)(i * 5 % 255) - 127;
			input.Analog[port][DreamcastController::AnalogInput::TriggerR] = i * 3 % 256;
		}
		test.Console->RunFrame();

		if(useMemoryViewer) {
			//Looking at the memory of both processors must not change anything for the program
			MemoryDumper* memory = test.Emu.InternalGetDebugger()->GetMemoryDumper();
			vector<uint8_t> values(0x1000);
			for(uint32_t addr = 0; addr < 0x10000000; addr += 0x100000) {
				memory->GetMemoryValues(MemoryType::DreamcastSh4Memory, addr, addr + 0xFFF, values.data());
			}
			for(uint32_t addr = 0; addr < 0x1000000; addr += 0x100000) {
				memory->GetMemoryValues(MemoryType::DreamcastArm7Memory, addr, addr + 0xFFF, values.data());
			}
		}

		if(i % 10 == 9) {
			for(MemoryType type : { MemoryType::DreamcastWorkRam, MemoryType::DreamcastSoundRam }) {
				ConsoleMemoryInfo memory = test.Emu.GetMemory(type);
				ram.push_back(CRC32::GetCRC((uint8_t*)memory.Memory, memory.Size));
			}
		}
	}

	result.Ram = GetChecksum(ram);
	result.Sound = GetChecksum(sound.Samples);
	result.Picture = GetSmallPicture(test);

	test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
	test.Emu.UnregisterInputProvider(&input);
	if(useMemoryViewer) {
		test.Emu.StopDebugger();
	}
	return true;
}

static int CheckPrograms(string folder, string listFile, bool record)
{
	if(record) {
		vector<fs::path> files;
		for(const fs::directory_entry& entry : fs::directory_iterator(folder)) {
			string extension = entry.path().extension().string();
			if(extension == ".elf" || extension == ".gdi" || extension == ".cdi" || extension == ".cue" || extension == ".chd") {
				files.push_back(entry.path());
			}
		}
		std::sort(files.begin(), files.end());

		std::ofstream out(listFile);
		out << "# Program or disc (tests/Dreamcast), then the checksums (CRC32) of the RAM and of the sound of 90 frames, and the colors of the last picture (20x15 parts)\n";
		for(const fs::path& path : files) {
			ProgramResult result;
			if(!RunProgram(path, result, false)) {
				std::cerr << "could not load " << path << "\n";
				return 1;
			}
			out << path.filename().string() << "|" << result.ToString() << "\n";
		}
		std::cout << files.size() << " programs recorded\n";
		return 0;
	}

	int count = 0;
	int failures = 0;
	std::ifstream list(listFile);
	string line;
	while(std::getline(list, line)) {
		if(line.empty() || line[0] == '#') {
			continue;
		}
		size_t separator = line.find('|');
		string name = line.substr(0, separator);
		ProgramResult expected = ProgramResult::FromString(line.substr(separator + 1));
		for(bool useMemoryViewer : { false, true }) {
			ProgramResult result;
			count++;
			string differences = RunProgram(fs::path(folder) / name, result, useMemoryViewer) ? result.GetDifferences(expected) : " not loaded";
			if(!differences.empty()) {
				std::cout << "FAIL " << name << (useMemoryViewer ? " (with the memory viewer)" : "") << ":" << differences << "\n";
				failures++;
			}
		}
	}
	std::cout << (count - failures) << "/" << count << " runs: picture, RAM and sound as expected\n";
	return count > 0 && failures == 0 ? 0 : 1;
}

//A keyboard, and a gamepad with two sticks
class TestKeyManager final : public IKeyManager
{
public:
	std::set<uint16_t> PressedKeys;
	std::map<uint16_t, int16_t> Axes;
	vector<uint16_t> Forces; //Vibration

	//Names of the keys: position in the list + 100
	vector<string> KeyNames = { "Pad1 LT Up", "Pad1 LT Down", "Pad1 LT Left", "Pad1 LT Right", "Pad1 L2", "Pad1 R2", "Pad1 LT X", "Pad1 LT Y", "Pad1 AL", "Pad1 AR", "Joy1 Y+", "Joy1 Y-", "Joy1 X-", "Joy1 X+", "Joy1 X", "Joy1 Y" };

	void RefreshState() override {}
	void UpdateDevices() override {}
	bool IsMouseButtonPressed(MouseButton button) override { return false; }
	bool IsKeyPressed(uint16_t keyCode) override { return PressedKeys.count(keyCode) > 0; }
	optional<int16_t> GetAxisPosition(uint16_t keyCode) override { return Axes.count(keyCode) ? optional<int16_t>(Axes[keyCode]) : std::nullopt; }
	vector<uint16_t> GetPressedKeys() override { return {}; }
	string GetKeyName(uint16_t keyCode) override { return keyCode >= 100 && keyCode < 100 + KeyNames.size() ? KeyNames[keyCode - 100] : "Key"; }

	uint16_t GetKeyCode(string keyName) override
	{
		auto result = std::find(KeyNames.begin(), KeyNames.end(), keyName);
		return result != KeyNames.end() ? (uint16_t)(100 + result - KeyNames.begin()) : 0;
	}

	bool SetKeyState(uint16_t scanCode, bool state) override { return false; }
	void ResetKeyState() override {}
	void SetDisabled(bool disabled) override {}
	void SetForceFeedback(uint16_t magnitudeRight, uint16_t magnitudeLeft) override { Forces.push_back(std::max(magnitudeRight, magnitudeLeft)); }
};

#include "features.h"

int main(int argc, char** argv)
{
	vector<string> args(argv + 1, argv + argc);
	fs::path home = fs::temp_directory_path() / ("dreamcast-check-" + std::to_string(getpid()));
	fs::create_directories(home);
	FolderUtilities::SetHomeFolder(home.string());
	MessageManager::SetOptions(false, false);

	int result = 2;
	if(args.size() >= 3 && args[0] == "programs") {
		result = CheckPrograms(args[1], args[2], args.size() > 3 && args[3] == "--record");
	} else if(args.size() >= 2 && args[0] == "features") {
		result = FeatureChecks(fs::absolute(args[1]), home).Run(vector<string>(args.begin() + 2, args.end()));
	} else {
		std::cerr << "usage: dreamcast-check programs DIR EXPECTED [--record] | dreamcast-check features DIR [PART...]\n";
	}
	fs::remove_all(home);
	std::cout.flush();
	_exit(result); //The library also has the application's own emulator, which was never started
}
