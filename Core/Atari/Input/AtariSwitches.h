#pragma once
#include "pch.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"
#include "Shared/MessageManager.h"
#include "Atari/Input/AtariControlDevice.h"
#include "Utilities/Serializer.h"

//The switches on the console itself. Select and Reset are buttons. The 3 others keep their position:
//they start at the position chosen in the settings, and a key flips them.
class AtariSwitches : public BaseControlDevice
{
private:
	bool _flipped[3] = {};
	bool _prevPressed[3] = {};

	static void DisplayPosition(int index, bool enabled)
	{
		//The switches can't be seen on the screen: tell the player what the key did
		switch(index) {
			case 0: MessageManager::DisplayMessage("Input", enabled ? "TV type: Black and white" : "TV type: Color"); break;
			case 1: MessageManager::DisplayMessage("Input", enabled ? "Left difficulty: A" : "Left difficulty: B"); break;
			case 2: MessageManager::DisplayMessage("Input", enabled ? "Right difficulty: A" : "Right difficulty: B"); break;
		}
	}

protected:
	string GetKeyNames() override
	{
		return "SRBlr";
	}

	void InternalSetStateFromInput() override
	{
		bool pressed[3] = {};
		for(KeyMapping& keyMapping : _keyMappings) {
			uint16_t* keys = keyMapping.CustomKeys + AtariCustomKeys::Switches;
			SetPressedState(Buttons::Select, keys[0]);
			SetPressedState(Buttons::Reset, keys[1]);
			for(int i = 0; i < 3; i++) {
				pressed[i] |= KeyManager::IsKeyPressed(keys[2 + i]);
			}
		}

		Atari2600Config& cfg = _emu->GetSettings()->GetAtari2600Config();
		bool position[3] = { cfg.BlackAndWhite, cfg.LeftDifficultyA, cfg.RightDifficultyA };
		for(int i = 0; i < 3; i++) {
			if(pressed[i] && !_prevPressed[i]) {
				_flipped[i] = !_flipped[i];
				DisplayPosition(i, position[i] != _flipped[i]);
			}
			_prevPressed[i] = pressed[i];
			SetBitValue(Buttons::BlackAndWhite + i, position[i] != _flipped[i]);
		}
	}

public:
	enum Buttons
	{
		Select = 0,
		Reset,
		BlackAndWhite,
		LeftDifficultyA,
		RightDifficultyA
	};

	AtariSwitches(Emulator* emu, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::AtariSwitches, BaseControlDevice::MapperInputPort, keyMappings)
	{
	}

	uint8_t GetValue()
	{
		return (
			0x34 |
			(IsPressed(Buttons::Reset) ? 0 : 0x01) |
			(IsPressed(Buttons::Select) ? 0 : 0x02) |
			(IsPressed(Buttons::BlackAndWhite) ? 0 : 0x08) |
			(IsPressed(Buttons::LeftDifficultyA) ? 0x40 : 0) |
			(IsPressed(Buttons::RightDifficultyA) ? 0x80 : 0));
	}

	uint8_t ReadRam(uint16_t addr) override { return GetValue(); }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "select", Buttons::Select },
			{ "reset", Buttons::Reset },
			{ "blackAndWhite", Buttons::BlackAndWhite },
			{ "leftDifficultyA", Buttons::LeftDifficultyA },
			{ "rightDifficultyA", Buttons::RightDifficultyA },
		};
	}
};
