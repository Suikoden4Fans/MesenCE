#include "pch.h"
#include "Atari/AtariControlManager.h"
#include "Atari/AtariConsole.h"
#include "Atari/AtariTia.h"
#include "Atari/Input/AtariDrivingController.h"
#include "Atari/Input/AtariJoystick.h"
#include "Atari/Input/AtariKeypad.h"
#include "Atari/Input/AtariPaddles.h"
#include "Atari/Input/AtariSwitches.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

AtariControlManager::AtariControlManager(Emulator* emu, AtariConsole* console) : BaseControlManager(emu, CpuType::Atari)
{
	_console = console;
}

ControllerType AtariControlManager::GetPortType(uint8_t port)
{
	Atari2600Config& cfg = _emu->GetSettings()->GetAtari2600Config();
	ControllerType type = port == 0 ? cfg.Port1.Type : cfg.Port2.Type;
	if(cfg.AutoDetectControllers && type != ControllerType::None) {
		ControllerType detectedType = port == 0 ? _gameInfo.LeftController : _gameInfo.RightController;
		return detectedType == ControllerType::None ? type : detectedType;
	}
	return type;
}

shared_ptr<BaseControlDevice> AtariControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	shared_ptr<BaseControlDevice> device;

	Atari2600Config& cfg = _emu->GetSettings()->GetAtari2600Config();
	KeyMappingSet keys = port == 0 ? cfg.Port1.Keys : cfg.Port2.Keys;

	switch(type) {
		default: break;
		case ControllerType::AtariJoystick: device.reset(new AtariJoystick(_emu, port, keys)); break;
		case ControllerType::AtariKeypad: device.reset(new AtariKeypad(_emu, port, keys)); break;

		//The mouse is used by the first controller that needs it
		case ControllerType::AtariPaddles: device.reset(new AtariPaddles(_emu, port, keys, port == 0 || GetPortType(0) != type)); break;
		case ControllerType::AtariDrivingController: device.reset(new AtariDrivingController(_emu, port, keys, port == 0 || GetPortType(0) != type)); break;
	}

	return device;
}

void AtariControlManager::UpdateControlDevices()
{
	EmuSettings* settings = _emu->GetSettings();
	Atari2600Config& cfg = settings->GetAtari2600Config();
	bool isUnchanged = settings->IsEqual(_prevConfig.Port1, cfg.Port1);
	isUnchanged &= settings->IsEqual(_prevConfig.Port2, cfg.Port2);
	isUnchanged &= settings->IsEqual(_prevConfig.Switches, cfg.Switches);
	isUnchanged &= settings->IsEqual(_prevConfig.AutoDetectControllers, cfg.AutoDetectControllers);
	if(isUnchanged && _controlDevices.size() > 0) {
		//Keep the devices if their configuration is unchanged (some of them have a position)
		return;
	}

	auto lock = _deviceLock.AcquireSafe();

	ClearDevices();
	_swapPorts = cfg.AutoDetectControllers && _gameInfo.SwapPorts;
	_swapPaddles = cfg.AutoDetectControllers && _gameInfo.SwapPaddles;
	for(int i = 0; i < 2; i++) {
		shared_ptr<BaseControlDevice> device = CreateControllerDevice(GetPortType(i), i);
		_ports[_swapPorts ? (i ^ 1) : i] = (AtariControlDevice*)device.get();
		if(device) {
			RegisterControlDevice(device);
		}
	}

	shared_ptr<BaseControlDevice> switches(new AtariSwitches(_emu, cfg.Switches.Keys));
	_switches = (AtariSwitches*)switches.get();
	RegisterControlDevice(switches);

	WritePortA(_portAOutput);
}

uint8_t AtariControlManager::ReadPortA()
{
	uint8_t pins[2];
	for(int i = 0; i < 2; i++) {
		pins[i] = _ports[i] && _ports[i]->IsConnected() ? _ports[i]->GetDirectionPins() : 0x0F;
		if(_swapPaddles && _ports[i] && _ports[i]->GetControllerType() == ControllerType::AtariPaddles) {
			pins[i] = (pins[i] & 0x03) | ((pins[i] & 0x04) << 1) | ((pins[i] & 0x08) >> 1);
		}
	}
	return (pins[0] << 4) | pins[1];
}

void AtariControlManager::WritePortA(uint8_t value)
{
	_portAOutput = value;
	if(_ports[0]) {
		_ports[0]->SetDirectionPins(value >> 4);
	}
	if(_ports[1]) {
		_ports[1]->SetDirectionPins(value & 0x0F);
	}

	//The keypads connect or disconnect their columns right away
	if(_console->GetTia()) {
		_console->GetTia()->UpdatePots();
	}
}

uint8_t AtariControlManager::ReadSwitches()
{
	uint8_t value = _switches ? _switches->GetValue() : 0x3F;
	return _simulateInput ? (value & ~0x03) : value;
}

bool AtariControlManager::GetFireButton(uint8_t port)
{
	return _simulateInput || (_ports[port] && _ports[port]->IsConnected() && _ports[port]->IsFirePressed());
}

AtariPotLine AtariControlManager::GetPotLine(uint8_t index)
{
	AtariControlDevice* device = _ports[index >> 1];
	if(!device || !device->IsConnected()) {
		return {};
	}
	bool swap = _swapPaddles && device->GetControllerType() == ControllerType::AtariPaddles;
	return device->GetPotLine((index & 0x01) ^ (swap ? 1 : 0));
}

void AtariControlManager::Serialize(Serializer& s)
{
	BaseControlManager::Serialize(s);
	SV(_portAOutput);

	if(!s.IsSaving()) {
		UpdateControlDevices();
	}

	for(uint8_t i = 0; i < _controlDevices.size(); i++) {
		SVI(_controlDevices[i]);
	}
}
