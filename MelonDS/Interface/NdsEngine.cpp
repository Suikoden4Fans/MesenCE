#include "NdsEngine.h"

using namespace melonDS;

static_assert(alignof(NdsEngine) <= __STDCPP_DEFAULT_NEW_ALIGNMENT__);

void* NdsEngine::operator new(size_t size)
{
	void* memory = ::operator new(size);
	memset(memory, 0, size);
	return memory;
}

void NdsEngine::operator delete(void* memory)
{
	::operator delete(memory);
}

uint8_t* NdsEngine::GetMemoryPointer(NdsMemoryId id, uint32_t& size)
{
	switch(id) {
		case NdsMemoryId::MainRam: size = MainRamMask + 1; return MainRAM;
		case NdsMemoryId::SharedWram: size = melonDS::SharedWRAMSize; return SharedWRAM;
		case NdsMemoryId::Arm7Wram: size = melonDS::ARM7WRAMSize; return ARM7WRAM;
		case NdsMemoryId::Itcm: size = ITCMPhysicalSize; return ARM9.ITCM;
		case NdsMemoryId::Dtcm: size = DTCMPhysicalSize; return ARM9.DTCM;
		case NdsMemoryId::PaletteRam: size = sizeof(GPU.Palette); return GPU.Palette;
		case NdsMemoryId::SpriteRam: size = sizeof(GPU.OAM); return GPU.OAM;
		case NdsMemoryId::Arm9Bios: size = (uint32_t)ARM9BIOS.size(); return ARM9BIOS.data();
		case NdsMemoryId::Arm7Bios: size = (uint32_t)ARM7BIOS.size(); return ARM7BIOS.data();

		case NdsMemoryId::VideoRam:
			//The 9 banks follow each other
			static_assert(sizeof(GPU.VRAM_A) + sizeof(GPU.VRAM_B) + sizeof(GPU.VRAM_C) + sizeof(GPU.VRAM_D) + sizeof(GPU.VRAM_E) + sizeof(GPU.VRAM_F) + sizeof(GPU.VRAM_G) + sizeof(GPU.VRAM_H) + sizeof(GPU.VRAM_I) == 0xA4000);
			size = 0xA4000;
			return GPU.VRAM_A;

		case NdsMemoryId::SaveRam: size = GetNDSSaveLength(); return GetNDSSave();

		case NdsMemoryId::PrgRom:
			if(GetNDSCart()) {
				size = GetNDSCart()->GetROMLength();
				return const_cast<uint8_t*>(GetNDSCart()->GetROM());
			}
			break;

		default: break;
	}

	size = 0;
	return nullptr;
}

NdsAddress NdsEngine::GetAbsoluteAddress(int cpu, uint32_t addr)
{
	//First bank that is mapped to an address
	auto getVramAddress = [this](uint32_t bankMask, uint32_t bankAddr) -> NdsAddress {
		for(int i = 0; i < 9; i++) {
			if(bankMask & (1 << i)) {
				return { (int32_t)((GPU.VRAM[i] - GPU.VRAM_A) + (bankAddr & GPU.VRAMMask[i])), NdsMemoryId::VideoRam };
			}
		}
		return {};
	};

	if(cpu == 0) {
		if(addr < ARM9.ITCMSize) {
			return { (int32_t)(addr & (ITCMPhysicalSize - 1)), NdsMemoryId::Itcm };
		} else if((addr & ARM9.DTCMMask) == ARM9.DTCMBase) {
			return { (int32_t)(addr & (DTCMPhysicalSize - 1)), NdsMemoryId::Dtcm };
		}

		switch(addr >> 24) {
			case 0x02: return { (int32_t)(addr & MainRamMask), NdsMemoryId::MainRam };

			case 0x03:
				if(SWRAM_ARM9.Mem) {
					return { (int32_t)((SWRAM_ARM9.Mem - SharedWRAM) + (addr & SWRAM_ARM9.Mask)), NdsMemoryId::SharedWram };
				}
				break;

			case 0x05: return { (int32_t)(addr & 0x7FF), NdsMemoryId::PaletteRam };

			case 0x06:
				switch((addr >> 21) & 0x07) {
					case 0: return getVramAddress(GPU.VRAMMap_ABG[(addr >> 14) & 0x1F], addr);
					case 1: return getVramAddress(GPU.VRAMMap_BBG[(addr >> 14) & 0x07], addr);
					case 2: return getVramAddress(GPU.VRAMMap_AOBJ[(addr >> 14) & 0x0F], addr);
					case 3: return getVramAddress(GPU.VRAMMap_BOBJ[(addr >> 14) & 0x07], addr);

					default: {
						uint32_t offset = addr & 0xFFFFF;
						if(offset < 0xA4000) {
							int bank = offset < 0x80000 ? (offset >> 17) : offset < 0x90000 ? 4 :
								offset < 0x94000															 ? 5 :
								offset < 0x98000															 ? 6 :
								offset < 0xA0000															 ? 7 :
																													8;
							if(GPU.VRAMMap_LCDC & (1 << bank)) {
								return { (int32_t)offset, NdsMemoryId::VideoRam };
							}
						}
						break;
					}
				}
				break;

			case 0x07: return { (int32_t)(addr & 0x7FF), NdsMemoryId::SpriteRam };

			case 0xFF:
				if((addr & 0xFFFFF000) == 0xFFFF0000) {
					return { (int32_t)(addr & 0xFFF), NdsMemoryId::Arm9Bios };
				}
				break;
		}
	} else {
		switch(addr >> 24) {
			case 0x00:
				if(addr < 0x4000) {
					return { (int32_t)addr, NdsMemoryId::Arm7Bios };
				}
				break;

			case 0x02: return { (int32_t)(addr & MainRamMask), NdsMemoryId::MainRam };

			case 0x03:
				if(!(addr & 0x800000) && SWRAM_ARM7.Mem) {
					return { (int32_t)((SWRAM_ARM7.Mem - SharedWRAM) + (addr & SWRAM_ARM7.Mask)), NdsMemoryId::SharedWram };
				}
				return { (int32_t)(addr & 0xFFFF), NdsMemoryId::Arm7Wram };

			case 0x06: return getVramAddress(GPU.VRAMMap_ARM7[(addr >> 17) & 0x01], addr);
		}
	}

	return {};
}

int64_t NdsEngine::GetRelativeAddress(int cpu, NdsAddress address)
{
	if(address.Offset < 0) {
		return -1;
	}

	uint32_t offset = (uint32_t)address.Offset;

	auto getWramAddress = [=, this](MemRegion& region, uint32_t base) -> int64_t {
		if(region.Mem) {
			uint32_t start = (uint32_t)(region.Mem - SharedWRAM);
			if(offset >= start && offset <= start + region.Mask) {
				return base + (offset - start);
			}
		}
		return -1;
	};

	auto getVramAddress = [=, this](const uint32_t* map, int pageCount, uint32_t pageSize, uint32_t base) -> int64_t {
		for(int i = 0; i < pageCount; i++) {
			if(map[i]) {
				uint32_t addr = base + i * pageSize + (offset & (pageSize - 1));
				NdsAddress abs = GetAbsoluteAddress(cpu, addr);
				if(abs.Memory == NdsMemoryId::VideoRam && abs.Offset == (int32_t)offset) {
					return addr;
				}
			}
		}
		return -1;
	};

	if(cpu == 0) {
		switch(address.Memory) {
			case NdsMemoryId::MainRam: return 0x02000000 + offset;
			case NdsMemoryId::SharedWram: return getWramAddress(SWRAM_ARM9, 0x03000000);
			case NdsMemoryId::Itcm: return ARM9.ITCMSize > offset ? (ARM9.ITCMSize > ITCMPhysicalSize ? ARM9.ITCMSize - ITCMPhysicalSize : 0) + offset : -1;
			case NdsMemoryId::Dtcm: return ARM9.DTCMBase != 0xFFFFFFFF ? (int64_t)(ARM9.DTCMBase + offset) : -1;
			case NdsMemoryId::PaletteRam: return 0x05000000 + offset;
			case NdsMemoryId::SpriteRam: return 0x07000000 + offset;
			case NdsMemoryId::Arm9Bios: return 0xFFFF0000 + offset;

			case NdsMemoryId::VideoRam: {
				NdsAddress lcdc = GetAbsoluteAddress(cpu, 0x06800000 + offset);
				if(lcdc.Memory == NdsMemoryId::VideoRam) {
					return 0x06800000 + offset;
				}
				int64_t result = getVramAddress(GPU.VRAMMap_ABG, 0x20, 0x4000, 0x06000000);
				if(result < 0) {
					result = getVramAddress(GPU.VRAMMap_BBG, 0x08, 0x4000, 0x06200000);
				}
				if(result < 0) {
					result = getVramAddress(GPU.VRAMMap_AOBJ, 0x10, 0x4000, 0x06400000);
				}
				if(result < 0) {
					result = getVramAddress(GPU.VRAMMap_BOBJ, 0x08, 0x4000, 0x06600000);
				}
				return result;
			}

			default: return -1;
		}
	} else {
		switch(address.Memory) {
			case NdsMemoryId::MainRam: return 0x02000000 + offset;
			case NdsMemoryId::SharedWram: return getWramAddress(SWRAM_ARM7, 0x037F8000);
			case NdsMemoryId::Arm7Wram: return 0x03800000 + offset;
			case NdsMemoryId::Arm7Bios: return offset;
			case NdsMemoryId::VideoRam: return getVramAddress(GPU.VRAMMap_ARM7, 2, 0x20000, 0x06000000);
			default: return -1;
		}
	}
}

void NdsEngine::SetHooks(bool instructions, bool accesses)
{
	if(_hookInstructions != instructions || _hookAccesses != accesses) {
		_hookInstructions = instructions;
		_hookAccesses = accesses;
		UpdateFilters();
	}
}

void NdsEngine::SetFrozen(NdsMemoryId id, uint32_t offset, uint32_t count, bool frozen)
{
	switch(id) {
		case NdsMemoryId::MainRam:
		case NdsMemoryId::SharedWram:
		case NdsMemoryId::Arm7Wram:
		case NdsMemoryId::Itcm:
		case NdsMemoryId::Dtcm:
			break;

		default: return;
	}

	uint32_t size;
	uint8_t* memory = GetMemoryPointer(id, size);

	std::vector<uint8_t>& flags = _frozen[(int)id];
	if(flags.empty()) {
		if(!frozen) {
			return;
		}
		flags.resize(size);
	}

	bool isTcm = id == NdsMemoryId::Itcm || id == NdsMemoryId::Dtcm;
	for(uint32_t i = offset; i < offset + count && i < size; i++) {
		if((flags[i] != 0) == frozen) {
			continue;
		}

		flags[i] = frozen;
		if(!isTcm) {
			_frozenCount += frozen ? 1 : -1;
		} else if(frozen) {
			_frozenTcm.push_back({ memory + i, memory[i] });
		} else {
			for(size_t j = 0; j < _frozenTcm.size(); j++) {
				if(_frozenTcm[j].Target == memory + i) {
					_frozenTcm.erase(_frozenTcm.begin() + j);
					break;
				}
			}
		}
	}

	UpdateFilters();
}

void NdsEngine::GetFrozen(NdsMemoryId id, uint32_t offset, uint32_t count, bool* out)
{
	std::vector<uint8_t>& flags = _frozen[(int)id];
	for(uint32_t i = 0; i < count; i++) {
		out[i] = offset + i < flags.size() && flags[offset + i];
	}
}

void NdsEngine::RefreshFrozenTcm()
{
	for(FrozenTcmByte& entry : _frozenTcm) {
		entry.Value = *entry.Target;
	}
}

bool NdsEngine::LoadState(uint8_t* data, uint32_t size)
{
	u8 previousMapping = WRAMCnt;

	Savestate state(data, size, false);
	if(state.Error || !DoSavestate(&state) || state.Error) {
		return false;
	}

	if(WRAMCnt != previousMapping) {
		//melonDS doesn't change which processor has which part of the shared RAM when it loads a state: games would stop
		//working when the state is loaded just after the start. Change it, then load the state again, because the
		//processors have already used the old addresses.
		u8 mapping = WRAMCnt;
		WRAMCnt = previousMapping;
		MapSharedWRAM(mapping);

		Savestate secondState(data, size, false);
		return DoSavestate(&secondState) && !secondState.Error;
	}
	return true;
}

void NdsEngine::DrawStartOfFrame(bool useRenderThread)
{
	melonDS::GPU3D& gpu3D = GPU.GPU3D;
	u32 polygonCount = gpu3D.RenderNumPolygons;
	if(useRenderThread) {
		//Only update the textures here. The thread draws the polygons when it starts.
		gpu3D.RenderNumPolygons = 0;
	}
	gpu3D.RenderFrameIdentical = false;
	GPU.GetRenderer().Start3DRendering();
	gpu3D.RenderNumPolygons = polygonCount;

	GPU.GetRenderer().DrawSprites(0);
}

void NdsEngine::DebugWrite(NdsMemoryId id, uint32_t offset, uint8_t value)
{
	uint32_t size;
	uint8_t* memory = GetMemoryPointer(id, size);
	if(offset >= size) {
		return;
	}

	memory[offset] = value;

	//melonDS keeps copies of the memory that is used to draw the picture: tell it what changed
	switch(id) {
		case NdsMemoryId::PaletteRam: GPU.WritePalette<u8>(offset, value); break;
		case NdsMemoryId::SpriteRam: GPU.WriteOAM<u8>(offset, value); break;

		case NdsMemoryId::VideoRam:
			for(int i = 8; i >= 0; i--) {
				uint32_t bankStart = (uint32_t)(GPU.VRAM[i] - GPU.VRAM_A);
				if(offset >= bankStart) {
					GPU.VRAMDirty[i][(offset - bankStart) / VRAMDirtyGranularity] = true;
					break;
				}
			}
			break;

		case NdsMemoryId::Itcm:
		case NdsMemoryId::Dtcm:
			for(FrozenTcmByte& entry : _frozenTcm) {
				if(entry.Target == memory + offset) {
					entry.Value = value;
				}
			}
			break;

		default: break;
	}
}
