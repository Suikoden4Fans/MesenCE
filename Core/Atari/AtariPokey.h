#pragma once
#include "pch.h"
#include "Atari/AtariTypes.h"
#include "Shared/Interfaces/IAudioProvider.h"
#include "Utilities/Audio/HermiteResampler.h"
#include "Utilities/ISerializable.h"

class Emulator;

//What is connected to the chip's input pins (nothing in 7800 cartridges)
class IAtariPokeyInput
{
public:
	virtual ~IAtariPokeyInput() {}

	//Position of a potentiometer: the number of scanlines (up to 228) it takes to charge its capacitor
	virtual uint8_t GetPotPosition(uint8_t index) = 0;

	//The chip scans a matrix of 64 keys, and has 2 inputs to read them
	virtual bool IsKeyPressed(uint8_t keyCode) = 0;
	virtual bool IsModifierPressed(uint8_t keyCode) = 0;
};

// POKEY: 4 sound channels, timers, random numbers, keyboard and paddles. Used by the Atari 5200, and by
// a few Atari 7800 cartridges. The serial port isn't connected to anything on these consoles.
//
// The noise generators, the clock dividers, the delays of the channels and the keyboard scanner
// are the ones of the chip's schematics, as implemented by the k7800 core for MiSTer (rtl/Pokey).
// Copyright (c) 2026 Jamie Blanks, MIT license. The levels of the output are the measurements
// published by Avery Lee (Altirra Hardware Reference Manual, appendix E).
class AtariPokey final : public ISerializable, public IAudioProvider
{
private:
	static constexpr uint32_t ClocksPerSample = 128;
	static constexpr uint32_t MaxSamples = 4000;
	static constexpr uint32_t MaxLevel = 824; //4 channels at full volume

	struct Channel
	{
		uint8_t Counter = 0;
		uint8_t ReloadDelay = 0;
		bool Output = false;
		bool FilterOutput = false; //High-pass filter (channels 1 and 2)
	};

	//Noise generators' outputs, sampled by the channels
	struct NoiseBits
	{
		bool Poly4;
		bool Poly5;
		bool Poly17;
	};

	Emulator* _emu = nullptr;
	IAtariPokeyInput* _input = nullptr;

	AtariPokeyState _state = {};
	Channel _channels[4];
	uint8_t _filterClock = 0;

	uint8_t _poly4 = 0;
	uint8_t _poly5 = 0;
	uint32_t _poly17 = 0;
	bool _poly17Output = false;
	bool _prevPoly9 = false;
	uint8_t _divider64 = 0x1F;
	uint8_t _divider15 = 0;

	uint8_t _keyScan = 0;
	uint8_t _keyLatch = 0;
	uint8_t _keyState = 3;
	bool _isBreakPressed = false;
	bool _isControlPressed = false;

	bool _isPotScanRunning = false;

	int16_t _mixingTable[MaxLevel + 1] = {};
	uint32_t _levelSum = 0;
	uint32_t _levelCount = 0;
	double _filteredSample = 0;
	int16_t _prevSample = 0;
	vector<int16_t> _samples;
	HermiteResampler _resampler;
	uint32_t _clockRate = 7159090;
	uint32_t* _volume = nullptr;
	std::function<void(uint32_t level)> _levelObserver;

	__forceinline bool IsInit() { return (_state.Skctl & 0x03) == 0; }
	__forceinline bool IsPaired(int channel) { return (_state.Audctl & (channel < 2 ? 0x10 : 0x08)) != 0; }
	__forceinline bool IsFast(int channel) { return (_state.Audctl & (channel == 0 ? 0x40 : 0x20)) != 0; }

	void ClockNoise();
	void ClockChannelPair(int low, bool baseClock, NoiseBits& oldNoise);
	void ReloadChannel(int channel);
	void ProcessTimer(int channel, NoiseBits& noise);
	void SetIrq(uint8_t flag);

	void ClockKeyboard();
	void ClockPots();

	uint32_t GetLevel();
	void AddSample(int16_t output);

public:
	AtariPokey(Emulator* emu, IAtariPokeyInput* input);
	~AtariPokey();

	void SetClockRate(uint32_t clockRate) { _clockRate = clockRate; }
	void SetVolume(uint32_t* volume) { _volume = volume; }

	//The chip runs at the CPU's speed: called once per CPU cycle, before the CPU accesses the bus.
	//The cycles of the 7800 don't always last the same time: clocks is the duration of this one.
	void ExecCycle(uint32_t clocks);

	uint8_t Read(uint8_t addr) { return Peek(addr); }
	uint8_t Peek(uint8_t addr);
	void Write(uint8_t addr, uint8_t value);

	bool IsIrqActive() { return ((_state.Irqst | 0x08) & _state.Irqen) != 0; }
	AtariPokeyState& GetState() { return _state; }

	//Either mixed with the sound of the console (7800 cartridges), or the only source of sound (5200)
	void MixAudio(int16_t* out, uint32_t sampleCount, uint32_t sampleRate) override;
	void PlayQueuedAudio();

	//Receives the level of the output (0-824) for each cycle (for tests)
	void SetLevelObserver(std::function<void(uint32_t level)> observer) { _levelObserver = observer; }

	void Serialize(Serializer& s) override;
};
