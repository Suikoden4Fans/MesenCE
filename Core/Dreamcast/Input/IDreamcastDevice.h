#pragma once
#include "Flycast/Interface/DreamcastCore.h"

class IDreamcastDevice
{
public:
	virtual ~IDreamcastDevice() = default;

	virtual void GetDeviceInput(DreamcastDeviceInput& input) = 0;
};
