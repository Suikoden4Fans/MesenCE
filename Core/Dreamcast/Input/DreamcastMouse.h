#pragma once
#include "pch.h"
#include "Dreamcast/Input/IDreamcastDevice.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/KeyManager.h"

class DreamcastMouse : public BaseControlDevice, public IDreamcastDevice
{
public:
	enum Buttons
	{
		Left = 0,
		Right,
		Middle
	};

protected:
	string GetKeyNames() override { return "LRM"; }
	bool HasCoordinates() override { return true; }

	void InternalSetStateFromInput() override
	{
		for(KeyMapping& keyMapping : _keyMappings) {
			SetPressedState(Buttons::Left, KeyManager::IsKeyPressed(keyMapping.CustomKeys[0]));
			SetPressedState(Buttons::Right, KeyManager::IsKeyPressed(keyMapping.CustomKeys[1]));
			SetPressedState(Buttons::Middle, KeyManager::IsKeyPressed(keyMapping.CustomKeys[2]));
		}
		SetMovement(KeyManager::GetMouseMovement(_emu, _emu->GetSettings()->GetInputConfig().MouseSensitivity));
	}

public:
	DreamcastMouse(Emulator* emu, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::DreamcastMouse, port, keyMappings)
	{
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	void GetDeviceInput(DreamcastDeviceInput& input) override
	{
		MouseMovement movement = GetMovement();
		input.Type = DreamcastDeviceType::Mouse;
		input.X = movement.dx;
		input.Y = movement.dy;
		input.Buttons = (IsPressed(Buttons::Left) ? DreamcastButtons::A : 0) | (IsPressed(Buttons::Right) ? DreamcastButtons::B : 0) | (IsPressed(Buttons::Middle) ? DreamcastButtons::Start : 0);
	}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "x", BaseControlDevice::DeviceXCoordButtonId, true },
			{ "y", BaseControlDevice::DeviceYCoordButtonId, true },
			{ "left", Buttons::Left },
			{ "right", Buttons::Right },
			{ "middle", Buttons::Middle },
		};
	}
};
