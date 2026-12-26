#pragma once
#include "pch.h"
#include "Flycast/Interface/DreamcastCore.h"
#include "Shared/BaseControlManager.h"
#include "Shared/SettingTypes.h"

class Emulator;

class DreamcastControlManager final : public BaseControlManager
{
private:
	DreamcastConfig _prevConfig = {};

	static ControllerConfig& GetPortConfig(DreamcastConfig& cfg, uint8_t port);

public:
	DreamcastControlManager(Emulator* emu);

	shared_ptr<BaseControlDevice> CreateControllerDevice(ControllerType type, uint8_t port) override;
	void UpdateControlDevices() override;

	void GetInput(DreamcastInput& input);

	void Serialize(Serializer& s) override;
};
