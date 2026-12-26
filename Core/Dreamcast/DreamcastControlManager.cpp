#include "pch.h"
#include "Dreamcast/DreamcastControlManager.h"
#include "Dreamcast/Input/IDreamcastDevice.h"
#include "Dreamcast/Input/DreamcastController.h"
#include "Dreamcast/Input/DreamcastLightGun.h"
#include "Dreamcast/Input/DreamcastMouse.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Utilities/Serializer.h"

DreamcastControlManager::DreamcastControlManager(Emulator* emu) : BaseControlManager(emu, CpuType::DreamcastSh4)
{
}

ControllerConfig& DreamcastControlManager::GetPortConfig(DreamcastConfig& cfg, uint8_t port)
{
	switch(port) {
		default: return cfg.Port1;
		case 1: return cfg.Port2;
		case 2: return cfg.Port3;
		case 3: return cfg.Port4;
	}
}

shared_ptr<BaseControlDevice> DreamcastControlManager::CreateControllerDevice(ControllerType type, uint8_t port)
{
	KeyMappingSet& keys = GetPortConfig(_emu->GetSettings()->GetDreamcastConfig(), port).Keys;
	switch(type) {
		case ControllerType::DreamcastController:
		case ControllerType::DreamcastArcadeStick: return shared_ptr<BaseControlDevice>(new DreamcastController(_emu, type, port, keys));
		case ControllerType::DreamcastMouse: return shared_ptr<BaseControlDevice>(new DreamcastMouse(_emu, port, keys));
		case ControllerType::DreamcastLightGun: return shared_ptr<BaseControlDevice>(new DreamcastLightGun(_emu, port, keys));
		default: return nullptr;
	}
}

void DreamcastControlManager::UpdateControlDevices()
{
	DreamcastConfig cfg = _emu->GetSettings()->GetDreamcastConfig();
	if(_emu->GetSettings()->IsEqual(_prevConfig, cfg) && _controlDevices.size() > 0) {
		//Do nothing if configuration is unchanged
		return;
	}

	auto lock = _deviceLock.AcquireSafe();
	ClearDevices();
	for(uint8_t i = 0; i < DreamcastInput::PortCount; i++) {
		shared_ptr<BaseControlDevice> device = CreateControllerDevice(GetPortConfig(cfg, i).Type, i);
		if(device) {
			RegisterControlDevice(device);
		}
	}
	_prevConfig = cfg;
}

void DreamcastControlManager::GetInput(DreamcastInput& input)
{
	for(shared_ptr<BaseControlDevice>& device : _controlDevices) {
		IDreamcastDevice* dreamcastDevice = dynamic_cast<IDreamcastDevice*>(device.get());
		if(dreamcastDevice) {
			DreamcastDeviceInput& deviceInput = input.Ports[device->GetPort()];
			deviceInput.HasMemoryCard = true;
			deviceInput.HasVibrationPack = _prevConfig.Vibration;
			dreamcastDevice->GetDeviceInput(deviceInput);
		}
	}
}

void DreamcastControlManager::Serialize(Serializer& s)
{
	BaseControlManager::Serialize(s);
	if(!s.IsSaving()) {
		UpdateControlDevices();
	}
	for(uint8_t i = 0; i < _controlDevices.size(); i++) {
		SVI(_controlDevices[i]);
	}
}
