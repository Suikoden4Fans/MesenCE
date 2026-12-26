#pragma once
#include "pch.h"
#include "Dreamcast/Input/IDreamcastDevice.h"
#include "Shared/BaseControlDevice.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/InputHud.h"
#include "Shared/KeyManager.h"

//It points to the place of the mouse. Shooting outside of the picture reloads in most games: the mouse can be outside of the picture, or
//the "Reload" key can be used.
class DreamcastLightGun : public BaseControlDevice, public IDreamcastDevice
{
private:
	static constexpr int WidescreenWidth = 853;

public:
	enum Buttons
	{
		Trigger = 0,
		Reload,
		B,
		Start,
		Up,
		Down,
		Left,
		Right
	};

protected:
	string GetKeyNames() override { return "TRBSudlr"; }
	bool HasCoordinates() override { return true; }

	void InternalSetStateFromInput() override
	{
		for(KeyMapping& keyMapping : _keyMappings) {
			for(int i = 0; i <= Buttons::Right; i++) {
				SetPressedState(i, KeyManager::IsKeyPressed(keyMapping.CustomKeys[i]));
			}
		}

		//Position on a picture of 640x480, whatever the resolution is. The widescreen picture is larger on both sides.
		MousePosition mouse = KeyManager::GetMousePosition();
		bool widescreen = _emu->GetSettings()->GetDreamcastConfig().Widescreen;
		MousePosition pos = {};
		pos.X = mouse.X < 0 ? -1 : (int16_t)(widescreen ? mouse.RelativeX * WidescreenWidth - (WidescreenWidth - 640) / 2 : mouse.RelativeX * 640);
		pos.Y = mouse.Y < 0 ? -1 : (int16_t)(mouse.RelativeY * 480);
		SetCoordinates(pos);
	}

public:
	DreamcastLightGun(Emulator* emu, uint8_t port, KeyMappingSet keyMappings) : BaseControlDevice(emu, ControllerType::DreamcastLightGun, port, keyMappings)
	{
	}

	uint8_t ReadRam(uint16_t addr) override { return 0; }
	void WriteRam(uint16_t addr, uint8_t value) override {}

	void GetDeviceInput(DreamcastDeviceInput& input) override
	{
		static constexpr uint32_t bits[] = {
			DreamcastButtons::A, DreamcastButtons::A, DreamcastButtons::B, DreamcastButtons::Start, DreamcastButtons::Up, DreamcastButtons::Down, DreamcastButtons::Left, DreamcastButtons::Right
		};

		MousePosition pos = GetCoordinates();
		input.Type = DreamcastDeviceType::LightGun;
		input.X = pos.X < 0 || IsPressed(Buttons::Reload) ? -1 : pos.X;
		input.Y = pos.Y < 0 || IsPressed(Buttons::Reload) ? -1 : pos.Y;
		for(uint8_t i = 0; i <= Buttons::Right; i++) {
			if(IsPressed(i)) {
				input.Buttons |= bits[i];
			}
		}
	}

	void InternalDrawController(InputHud& hud) override
	{
		hud.DrawOutline(11, 14);
		hud.DrawButton(1, 1, 3, 5, IsPressed(Buttons::Trigger) || IsPressed(Buttons::Reload));
		hud.DrawButton(5, 1, 2, 4, IsPressed(Buttons::Start));
	}

	vector<DeviceButtonName> GetKeyNameAssociations() override
	{
		return {
			{ "x", BaseControlDevice::DeviceXCoordButtonId, true },
			{ "y", BaseControlDevice::DeviceYCoordButtonId, true },
			{ "trigger", Buttons::Trigger },
			{ "reload", Buttons::Reload },
			{ "b", Buttons::B },
			{ "start", Buttons::Start },
			{ "up", Buttons::Up },
			{ "down", Buttons::Down },
			{ "left", Buttons::Left },
			{ "right", Buttons::Right },
		};
	}
};
