#pragma once
#include "pch.h"

class FrozenAddressManager
{
protected:
	unordered_set<uint32_t> _frozenAddresses;

	//RAM that repeats until the end of the address space: all copies use the last copy's addresses
	uint32_t _mirrorStart = UINT32_MAX;
	uint32_t _mirrorMask = 0;

	uint32_t GetUniqueAddress(uint32_t addr)
	{
		return addr >= _mirrorStart ? (addr | _mirrorMask) : addr;
	}

public:
	void SetMirroredRam(uint32_t start, uint32_t mask)
	{
		_mirrorStart = start;
		_mirrorMask = mask;
	}

	void UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
	{
		if(freeze) {
			for(uint32_t i = start; i <= end; i++) {
				_frozenAddresses.emplace(GetUniqueAddress(i));
			}
		} else {
			for(uint32_t i = start; i <= end; i++) {
				_frozenAddresses.erase(GetUniqueAddress(i));
			}
		}
	}

	bool IsFrozenAddress(uint32_t addr)
	{
		return _frozenAddresses.size() > 0 && _frozenAddresses.find(GetUniqueAddress(addr)) != _frozenAddresses.end();
	}

	void GetFrozenState(uint32_t start, uint32_t end, bool* outState)
	{
		for(uint32_t i = start; i <= end; i++) {
			outState[i - start] = _frozenAddresses.find(GetUniqueAddress(i)) != _frozenAddresses.end();
		}
	}
};