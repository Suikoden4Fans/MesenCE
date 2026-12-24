#pragma once
#include "pch.h"
#include "Atari/AtariTypes.h"
#include "Atari/AtariTiaObjects.h"
#include "Atari/Carts/Atari2600GameInfo.h"
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"

class AtariConsole;
class AtariControlDevice;
class AtariSwitches;

class AtariControlManager final : public BaseControlManager
{
private:
	AtariConsole* _console = nullptr;
	Atari2600Config _prevConfig = {};

	AtariControlDevice* _ports[2] = {};
	AtariSwitches* _switches = nullptr;
	uint8_t _portAOutput = 0xFF;

	//Controllers the game was made for
	Atari2600GameInfo _gameInfo = {};
	bool _swapPorts = false;
	bool _swapPaddles = false;

	//Presses all the buttons, while the TV format is being detected
	bool _simulateInput = false;

	ControllerType GetPortType(uint8_t port);

public:
	AtariControlManager(Emulator* emu, AtariConsole* console);

	void SetGameInfo(Atari2600GameInfo& info) { _gameInfo = info; }
	void SetSimulatedInput(bool enabled) { _simulateInput = enabled; }

	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	void UpdateControlDevices() override;

	//RIOT port A: left controller on bits 4-7, right controller on bits 0-3
	uint8_t ReadPortA();
	void WritePortA(uint8_t value);

	//RIOT port B
	uint8_t ReadSwitches();

	//TIA inputs: INPT4-5 and INPT0-3
	bool GetFireButton(uint8_t port);
	AtariPotLine GetPotLine(uint8_t index);

	void Serialize(Serializer& s) override;
};
