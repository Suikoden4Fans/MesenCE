/* This project's code that needs what is private in ss.c (which includes this file at its end, see patches/mesen.patch):
 * the memory viewer, frozen memory and the debugger's access to the two SH-2 processors. */

#include <stdlib.h>
#include "SaturnGlue.h"
#include "../src/mednafen/ss/cart/backup.h"

/* The part of the memory map that is ordinary memory */
#define ADDRESS_MASK 0x07FFFFFFU

uint16_t* VDP2_GetColorRamPointer(void); /* patched vdp2.c */
void VDP2REND_Write16_DB(uint32_t A, uint16_t DB) MDFN_HOT; /* vdp2_render.c */
MDFN_HIDE extern uint16_t* VDP1_FBDrawWhichPtr; /* vdp1.c */

static uint8_t* GetMappedMemory(uint32_t addr)
{
	return (uint8_t*)(SH7095_FastMap[addr >> SH7095_EXT_MAP_GRAN_BITS] + addr);
}

uint8_t* SaturnGlue_GetMemory(int id, uint32_t* size, bool* swizzled)
{
	*size = 0;
	*swizzled = true;
	switch(id) {
		case SATURN_MEM_WORK_RAM_HIGH: *size = 0x100000; return (uint8_t*)WorkRAMH;
		case SATURN_MEM_WORK_RAM_LOW: *size = 0x100000; return (uint8_t*)WorkRAML;
		case SATURN_MEM_VDP1_RAM: *size = 0x80000; return GetMappedMemory(0x05C00000);
		case SATURN_MEM_VDP1_FRAME_BUFFER: *size = 0x80000; return (uint8_t*)VDP1_FB;
		case SATURN_MEM_VDP2_RAM: *size = 0x80000; return GetMappedMemory(0x05E00000);
		case SATURN_MEM_COLOR_RAM: *size = 0x1000; return (uint8_t*)VDP2_GetColorRamPointer();
		case SATURN_MEM_SOUND_RAM: *size = 0x80000; return GetMappedMemory(0x05A00000);
		case SATURN_MEM_BIOS: *size = 0x80000; return (uint8_t*)BIOSROM;

		case SATURN_MEM_BACKUP_RAM:
			*size = sizeof(BackupRAM);
			*swizzled = false;
			return BackupRAM;

		case SATURN_MEM_CART_RAM:
			if(ActiveCartType == CART_EXTRAM_1M || ActiveCartType == CART_EXTRAM_4M) {
				/* 1 MB: two blocks of 512 KB */
				*size = ActiveCartType == CART_EXTRAM_4M ? 0x400000 : 0x280000;
				return GetMappedMemory(0x02400000);
			} else if(ActiveCartType == CART_BACKUP_MEM) {
				const char* extension;
				return SaturnGlue_GetCartBackup(size, &extension, swizzled);
			}
			return NULL;
	}
	return NULL;
}

/* The color RAM is in another order than the addresses in one of its modes */
static uint32_t GetColorRamOffset(uint32_t offset)
{
	bool is24bit = ((VDP2_Read16_DB(0x05F8000E) >> 12) & 0x03) >= 2;
	if(is24bit) {
		return ((offset >> 1) & 0x7FE) | ((offset & 0x02) << 10) | (offset & 0x01);
	}
	return offset;
}

int32_t SaturnDebug_GetOffset(uint32_t addr, int* memory)
{
	*memory = SATURN_MEM_NONE;
	if((addr >> 29) > 1) {
		/* Cache, registers of the processor */
		return -1;
	}

	addr &= ADDRESS_MASK;
	if(addr >= 0x06000000) {
		*memory = SATURN_MEM_WORK_RAM_HIGH;
		return addr & 0xFFFFF;
	} else if(addr < 0x00100000) {
		*memory = SATURN_MEM_BIOS;
		return addr & 0x7FFFF;
	} else if(addr < 0x00200000) {
		if(addr >= 0x00180000 && (addr & 1)) {
			*memory = SATURN_MEM_BACKUP_RAM;
			return (addr >> 1) & 0x7FFF;
		}
	} else if(addr < 0x00300000) {
		*memory = SATURN_MEM_WORK_RAM_LOW;
		return addr & 0xFFFFF;
	} else if(addr >= 0x02400000 && addr < 0x02800000) {
		if(ActiveCartType == CART_EXTRAM_4M) {
			*memory = SATURN_MEM_CART_RAM;
			return addr & 0x3FFFFF;
		} else if(ActiveCartType == CART_EXTRAM_1M) {
			*memory = SATURN_MEM_CART_RAM;
			return addr & 0x27FFFF;
		}
	} else if(addr >= 0x04000000 && addr < 0x05000000) {
		if(ActiveCartType == CART_BACKUP_MEM && (addr & 1) && addr < 0x04FFFFFE) {
			uint32_t size;
			bool swizzled;
			SaturnGlue_GetMemory(SATURN_MEM_CART_RAM, &size, &swizzled);
			*memory = SATURN_MEM_CART_RAM;
			return (addr >> 1) & (size - 1);
		}
	} else if(addr >= 0x05A00000 && addr < 0x05A80000) {
		*memory = SATURN_MEM_SOUND_RAM;
		return addr & 0x7FFFF;
	} else if(addr >= 0x05C00000 && addr < 0x05C80000) {
		*memory = SATURN_MEM_VDP1_RAM;
		return addr & 0x7FFFF;
	} else if(addr >= 0x05C80000 && addr < 0x05D00000) {
		*memory = SATURN_MEM_VDP1_FRAME_BUFFER;
		return (addr & 0x3FFFF) | (VDP1_FBDrawWhichPtr == VDP1_FB[1] ? 0x40000 : 0);
	} else if(addr >= 0x05E00000 && addr < 0x05F00000) {
		*memory = SATURN_MEM_VDP2_RAM;
		return addr & 0x7FFFF;
	} else if(addr >= 0x05F00000 && addr < 0x05F80000) {
		*memory = SATURN_MEM_COLOR_RAM;
		return GetColorRamOffset(addr & 0xFFF);
	}
	return -1;
}

int64_t SaturnDebug_GetAddress(int memory, uint32_t offset)
{
	switch(memory) {
		case SATURN_MEM_WORK_RAM_HIGH: return 0x06000000 + offset;
		case SATURN_MEM_WORK_RAM_LOW: return 0x00200000 + offset;
		case SATURN_MEM_VDP1_RAM: return 0x05C00000 + offset;
		case SATURN_MEM_VDP2_RAM: return 0x05E00000 + offset;
		case SATURN_MEM_SOUND_RAM: return 0x05A00000 + offset;
		case SATURN_MEM_BACKUP_RAM: return 0x00180001 + offset * 2;
		case SATURN_MEM_BIOS: return offset;

		case SATURN_MEM_VDP1_FRAME_BUFFER:
			/* The other frame buffer is being shown: the processors can't see it */
			return ((offset & 0x40000) != 0) == (VDP1_FBDrawWhichPtr == VDP1_FB[1]) ? (int64_t)(0x05C80000 + (offset & 0x3FFFF)) : -1;

		case SATURN_MEM_COLOR_RAM:
			if(GetColorRamOffset(4) != 4) {
				/* Opposite of GetColorRamOffset */
				return 0x05F00000 + ((offset & 0x7FE) << 1) + ((offset >> 10) & 0x02) + (offset & 0x01);
			}
			return 0x05F00000 + offset;

		case SATURN_MEM_CART_RAM:
			if(ActiveCartType == CART_BACKUP_MEM) {
				return 0x04000001 + offset * 2;
			}
			return (ActiveCartType == CART_EXTRAM_4M || (offset & 0x180000) == 0) ? (int64_t)(0x02400000 + offset) : -1;
	}
	return -1;
}

/* The processors keep copies of the memory in their caches: they must see the new value, too */
static void UpdateCaches(int memory, uint32_t offset, uint8_t value)
{
	unsigned c;
	unsigned way;
	const uint32_t set = (offset >> 4) & 0x3F;
	for(c = 0; c < 2; c++) {
		for(way = 0; way < 4; way++) {
			const uint32_t tag = CPU[c].CacheTags[set][way];
			if(!(tag & 1)) {
				int cachedMemory;
				int32_t cachedOffset = SaturnDebug_GetOffset((tag & (0x7FFFF << 10)) | (offset & 0x3FF), &cachedMemory);
				if(cachedMemory == memory && cachedOffset == (int32_t)offset) {
					CPU[c].CacheData[set][way][NE32ASU8_IDX_ADJ(uint8_t, offset & 0x0F)] = value;
				}
			}
		}
	}
}

/* ---- Frozen memory ---- */

#define FREEZE_BLOCK_SIZE 64

typedef struct FrozenMemory
{
	/* In the same order as the memory (swizzled). Mask: $FF for each frozen byte. */
	uint8_t* Mask;
	uint8_t* Data;
	uint32_t Size;
	uint32_t Count;
} FrozenMemory;

static FrozenMemory frozenMemory[SATURN_MEM_COUNT];
static uint32_t frozenTotal; /* number of frozen bytes */

typedef struct FrozenBlock
{
	int Memory;
	uint32_t Offset;
} FrozenBlock;

/* The blocks with at least 1 frozen byte */
static FrozenBlock* frozenBlocks;
static uint32_t frozenBlockCount;
static uint32_t frozenBlockCapacity;

static void UpdateFrozenBlocks(void)
{
	int id;
	uint32_t i;
	uint32_t j;
	frozenBlockCount = 0;
	for(id = 0; id < SATURN_MEM_COUNT; id++) {
		const FrozenMemory* frozen = &frozenMemory[id];
		if(!frozen->Count) {
			continue;
		}
		for(i = 0; i < frozen->Size; i += FREEZE_BLOCK_SIZE) {
			uint64_t any = 0;
			for(j = 0; j < FREEZE_BLOCK_SIZE; j += 8) {
				uint64_t mask;
				memcpy(&mask, frozen->Mask + i + j, 8);
				any |= mask;
			}
			if(!any) {
				continue;
			}
			if(frozenBlockCount == frozenBlockCapacity) {
				uint32_t capacity = frozenBlockCapacity ? frozenBlockCapacity * 2 : 64;
				FrozenBlock* blocks = (FrozenBlock*)realloc(frozenBlocks, capacity * sizeof(FrozenBlock));
				if(!blocks) {
					return;
				}
				frozenBlocks = blocks;
				frozenBlockCapacity = capacity;
			}
			frozenBlocks[frozenBlockCount].Memory = id;
			frozenBlocks[frozenBlockCount].Offset = i;
			frozenBlockCount++;
		}
	}
}

/* The VDP2 has its own copy of its memories, used by the thread that draws the picture */
static void UpdateVdp2Copy(int memory, uint32_t rawOffset, const uint8_t* data)
{
	if(memory == SATURN_MEM_VDP2_RAM) {
		VDP2REND_Write16_DB(0x05E00000 + (rawOffset & ~1U), *(const uint16_t*)(data + (rawOffset & ~1U)));
	} else if(memory == SATURN_MEM_COLOR_RAM) {
		VDP2REND_Write16_DB((uint32_t)SaturnDebug_GetAddress(memory, rawOffset & ~1U), *(const uint16_t*)(data + (rawOffset & ~1U)));
	}
}

/* Other parts of the console than the processors (DMA, sound...) have written to the memory: the frozen bytes get their values back */
static NO_INLINE void RestoreFrozenMemory(void)
{
	uint32_t i;
	uint32_t j;
	int lastId = SATURN_MEM_NONE;
	uint8_t* memory = NULL;
	for(i = 0; i < frozenBlockCount; i++) {
		const int id = frozenBlocks[i].Memory;
		const uint32_t offset = frozenBlocks[i].Offset;
		if(id != lastId) {
			uint32_t size;
			bool swizzled;
			memory = SaturnGlue_GetMemory(id, &size, &swizzled);
			lastId = id;
		}
		for(j = offset; j < offset + FREEZE_BLOCK_SIZE; j += 8) {
			uint64_t mask;
			uint64_t data;
			uint64_t current;
			memcpy(&mask, frozenMemory[id].Mask + j, 8);
			memcpy(&data, frozenMemory[id].Data + j, 8);
			memcpy(&current, memory + j, 8);
			if((current ^ data) & mask) {
				current = (current & ~mask) | (data & mask);
				memcpy(memory + j, &current, 8);
				if(id == SATURN_MEM_VDP2_RAM || id == SATURN_MEM_COLOR_RAM) {
					uint32_t k;
					for(k = 0; k < 8; k += 2) {
						UpdateVdp2Copy(id, j + k, memory);
					}
				}
			}
		}
	}
}

/* Called after everything that can write to memory without the processors (see patches/mesen.patch) */
void SaturnDebug_AfterDma(void)
{
	if(MDFN_UNLIKELY(frozenTotal)) {
		RestoreFrozenMemory();
	}
}

/* Value that is really written by a processor */
static uint32_t FilterWrite(uint32_t addr, uint32_t value, unsigned size)
{
	int id;
	unsigned i;
	const int32_t offset = SaturnDebug_GetOffset(addr & ~(size - 1), &id);
	if(offset >= 0 && frozenMemory[id].Count) {
		const bool swizzled = id != SATURN_MEM_BACKUP_RAM && !(id == SATURN_MEM_CART_RAM && ActiveCartType == CART_BACKUP_MEM);
		if(!swizzled) {
			/* 8-bit memories on a 16-bit bus: only the lower byte is used */
			if(frozenMemory[id].Mask[offset]) {
				value = (value & ~0xFFU) | frozenMemory[id].Data[offset];
			}
			return value;
		}
		for(i = 0; i < size; i++) {
			const uint32_t raw = (offset + i) ^ 1;
			if(frozenMemory[id].Mask[raw]) {
				const unsigned shift = (size - 1 - i) * 8;
				value = (value & ~(0xFFU << shift)) | ((uint32_t)frozenMemory[id].Data[raw] << shift);
			}
		}
	}
	return value;
}

/* ---- The processors' accesses ---- */

/* SH7095 has a table of functions for each kind of access, by the 3 upper bits of the address. While something needs it, the
 * functions below take their place, and call them. */
typedef struct AccessFunctions
{
	uint8_t (MDFN_FASTCALL *Read8[8])(uint32_t A);
	uint16_t (MDFN_FASTCALL *Read16[8])(uint32_t A);
	uint32_t (MDFN_FASTCALL *Read32[8])(uint32_t A);
	uint16_t (MDFN_FASTCALL *Read16I[8])(uint32_t A);
	uint32_t (MDFN_FASTCALL *Read32I[8])(uint32_t A);
	void (MDFN_FASTCALL *Write8[8])(uint32_t A, uint8_t);
	void (MDFN_FASTCALL *Write16[8])(uint32_t A, uint16_t);
	void (MDFN_FASTCALL *Write32[8])(uint32_t A, uint32_t);
} AccessFunctions;

static AccessFunctions access[2];
static bool hookWrites;

#define DEFINE_WRITE_HOOKS(cpu) \
	static MDFN_FASTCALL void HookWrite8_##cpu(uint32_t A, uint8_t V) \
	{ \
		access[cpu].Write8[A >> 29](A, (uint8_t)FilterWrite(A, V, 1)); \
	} \
	static MDFN_FASTCALL void HookWrite16_##cpu(uint32_t A, uint16_t V) \
	{ \
		access[cpu].Write16[A >> 29](A, (uint16_t)FilterWrite(A, V, 2)); \
	} \
	static MDFN_FASTCALL void HookWrite32_##cpu(uint32_t A, uint32_t V) \
	{ \
		access[cpu].Write32[A >> 29](A, FilterWrite(A, V, 4)); \
	}

DEFINE_WRITE_HOOKS(0)
DEFINE_WRITE_HOOKS(1)

/* The second processor doesn't use the table when the cache is emulated completely */
static INLINE uint32_t SaturnDebug_FilterSlaveWrite(uint32_t A, uint32_t V, unsigned size)
{
	return MDFN_UNLIKELY(hookWrites) ? FilterWrite(A, V, size) : V;
}

/* Called each time that the functions of the regions "first" to "last" were chosen again */
static void SaturnDebug_HookAccesses(SH7095* z, unsigned first, unsigned last)
{
	unsigned i;
	const unsigned cpu = z == &CPU[1];
	if(MDFN_LIKELY(!hookWrites)) {
		return;
	}

	for(i = first; i <= last; i++) {
		access[cpu].Write8[i] = z->MWFP8[i];
		access[cpu].Write16[i] = z->MWFP16[i];
		access[cpu].Write32[i] = z->MWFP32[i];
		z->MWFP8[i] = cpu ? HookWrite8_1 : HookWrite8_0;
		z->MWFP16[i] = cpu ? HookWrite16_1 : HookWrite16_0;
		z->MWFP32[i] = cpu ? HookWrite32_1 : HookWrite32_0;
	}
}

static void UpdateHooks(void)
{
	unsigned c;
	hookWrites = frozenTotal != 0;
	for(c = 0; c < 2; c++) {
		if(CPU[c].cpu_name) {
			/* These call SaturnDebug_HookAccesses */
			SH7095_RecalcMRWFP_0(&CPU[c]);
			SH7095_RecalcMRWFP_1_7(&CPU[c]);
		}
	}
}

void SaturnDebug_SetFrozen(int memory, uint32_t offset, uint32_t count, bool isFrozen)
{
	uint32_t i;
	uint32_t size;
	bool swizzled;
	FrozenMemory* frozen = &frozenMemory[memory];
	const uint8_t* data = SaturnGlue_GetMemory(memory, &size, &swizzled);
	if(!data || offset >= size || memory == SATURN_MEM_BIOS || memory == SATURN_MEM_VDP1_FRAME_BUFFER) {
		return;
	}
	if(count > size - offset) {
		count = size - offset;
	}

	if(frozen->Size != size) {
		/* First use, or another cartridge */
		frozenTotal -= frozen->Count;
		free(frozen->Mask);
		free(frozen->Data);
		memset(frozen, 0, sizeof(*frozen));
		if(isFrozen) {
			frozen->Mask = (uint8_t*)calloc(size, 1);
			frozen->Data = (uint8_t*)calloc(size, 1);
			if(frozen->Mask && frozen->Data) {
				frozen->Size = size;
			}
		}
	}

	if(frozen->Size) {
		for(i = offset; i < offset + count; i++) {
			const uint32_t raw = swizzled ? i ^ 1 : i;
			if((frozen->Mask[raw] != 0) != isFrozen) {
				frozen->Mask[raw] = isFrozen ? 0xFF : 0;
				frozen->Data[raw] = data[raw];
				frozen->Count += isFrozen ? 1 : -1;
				frozenTotal += isFrozen ? 1 : -1;
			}
		}
	}

	UpdateFrozenBlocks();
	if(hookWrites != (frozenTotal != 0)) {
		UpdateHooks();
	}
}

void SaturnDebug_GetFrozen(int memory, uint32_t offset, uint32_t count, bool* out)
{
	uint32_t i;
	uint32_t size;
	bool swizzled;
	const FrozenMemory* frozen = &frozenMemory[memory];
	SaturnGlue_GetMemory(memory, &size, &swizzled);
	for(i = 0; i < count; i++) {
		const uint32_t raw = swizzled ? (offset + i) ^ 1 : offset + i;
		out[i] = frozen->Count && raw < frozen->Size && frozen->Mask[raw];
	}
}

/* The memory was replaced (save state): the frozen bytes keep their new values */
void SaturnDebug_RefreshFrozen(void)
{
	int id;
	uint32_t size;
	bool swizzled;
	if(frozenTotal) {
		for(id = 0; id < SATURN_MEM_COUNT; id++) {
			if(frozenMemory[id].Count) {
				const uint8_t* data = SaturnGlue_GetMemory(id, &size, &swizzled);
				if(data && size == frozenMemory[id].Size) {
					memcpy(frozenMemory[id].Data, data, size);
				}
			}
		}
	}
}

void SaturnDebug_ClearFrozen(void)
{
	int id;
	for(id = 0; id < SATURN_MEM_COUNT; id++) {
		free(frozenMemory[id].Mask);
		free(frozenMemory[id].Data);
		memset(&frozenMemory[id], 0, sizeof(frozenMemory[id]));
	}
	frozenTotal = 0;
	frozenBlockCount = 0;
	hookWrites = false;
}

uint8_t SaturnDebug_Read(int memory, uint32_t offset)
{
	uint32_t size;
	bool swizzled;
	const uint8_t* data = SaturnGlue_GetMemory(memory, &size, &swizzled);
	return data && offset < size ? data[swizzled ? offset ^ 1 : offset] : 0;
}

void SaturnDebug_Write(int memory, uint32_t offset, uint8_t value)
{
	uint32_t size;
	bool swizzled;
	uint8_t* data = SaturnGlue_GetMemory(memory, &size, &swizzled);
	if(data && offset < size) {
		const uint32_t raw = swizzled ? offset ^ 1 : offset;
		data[raw] = value;
		if(frozenMemory[memory].Count && raw < frozenMemory[memory].Size) {
			frozenMemory[memory].Data[raw] = value;
		}
		UpdateVdp2Copy(memory, raw, data);
		UpdateCaches(memory, offset, value);
		if(memory == SATURN_MEM_BACKUP_RAM) {
			BackupRAM_Dirty = true;
		} else if(memory == SATURN_MEM_CART_RAM && !swizzled) {
			CartNV_Dirty = true;
		}
	}
}
