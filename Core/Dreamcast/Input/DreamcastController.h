#pragma once
#include "pch.h"
#include "Dreamcast/Input/IDreamcastDevice.h"
#include "Shared/BaseControlDevice.h"

class Emulator;

//Standard controller: with an analog stick and 2 analog triggers. Arcade stick: only buttons, with Z and C.
class DreamcastController : public BaseControlDevice, public IDreamcastDevice
{
public:
	enum Buttons
	{
		Up = 0,
		Down,
		Left,
		Right,
		Start,
		A,
		B,
		X,
		Y,
		Z, //Arcade stick only
		C, //Arcade stick only
	};

	enum AnalogInput
	{
		StickX = 0, //-127: left, 127: right
		StickY, //-127: up, 127: down
		TriggerL, //0 to 255
		TriggerR,
		Count
	};

private:
	//A key, or a part of an axis of a gamepad
	struct AnalogKey
	{
		uint16_t Key = 0;
		uint16_t AxisKey = 0; //0 for keys that are only pressed or not
		int Sign = 0; //0: trigger
	};

	struct AnalogKeys
	{
		AnalogKey Stick[4]; //Up, down, left, right
		AnalogKey Triggers[2];
	};

	uint32_t _turboSpeed = 0;
	vector<AnalogKeys> _analogKeys;

	static AnalogKey GetAnalogKey(uint16_t key);
	double GetAnalogPosition(const AnalogKey& key);

protected:
	string GetKeyNames() override;
	void InternalSetStateFromInput() override;

public:
	DreamcastController(Emulator* emu, ControllerType type, uint8_t port, KeyMappingSet keyMappings);

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	int GetAnalogValue(AnalogInput input);
	void SetAnalogValue(AnalogInput input, int value);

	void SetTextState(string state) override;
	string GetTextState() override;

	void GetDeviceInput(DreamcastDeviceInput& input) override;

	void InternalDrawController(InputHud& hud) override;
	vector<DeviceButtonName> GetKeyNameAssociations() override;
};
