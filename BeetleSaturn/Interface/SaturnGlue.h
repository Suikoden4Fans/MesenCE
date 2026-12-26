#pragma once

/* C functions between Beetle Saturn's code (C) and SaturnCore (C++). Everything is global in Beetle Saturn: only one console can
 * exist at a time. SaturnCore hides this. */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C"
{
#endif

	/* Same order as SaturnMemoryId */
	enum
	{
		SATURN_MEM_NONE,
		SATURN_MEM_WORK_RAM_HIGH,
		SATURN_MEM_WORK_RAM_LOW,
		SATURN_MEM_VDP1_RAM,
		SATURN_MEM_VDP1_FRAME_BUFFER,
		SATURN_MEM_VDP2_RAM,
		SATURN_MEM_COLOR_RAM,
		SATURN_MEM_SOUND_RAM,
		SATURN_MEM_BACKUP_RAM,
		SATURN_MEM_CART_RAM,
		SATURN_MEM_BIOS,
		SATURN_MEM_COUNT
	};

	/* Same order as SaturnCartridgeType */
	enum
	{
		SATURN_CART_AUTO,
		SATURN_CART_NONE,
		SATURN_CART_BACKUP_RAM,
		SATURN_CART_RAM_1M,
		SATURN_CART_RAM_4M,
		SATURN_CART_ROM
	};

	/* Same order as SaturnCacheMode */
	enum
	{
		SATURN_CACHE_AUTO,
		SATURN_CACHE_FAST,
		SATURN_CACHE_ACCURATE
	};

	typedef struct SaturnGlueHost
	{
		void* Context;
		void (*Log)(void* context, bool isError, const char* message);

		/* Debugger. cpu: 0 = main processor, 1 = second processor, 2 = sound processor (68000) */
		void (*ProcessInstruction)(void* context, int cpu, uint32_t pc, uint16_t opCode);
		void (*ProcessInterrupt)(void* context, int cpu, uint32_t returnAddress, uint32_t address);
		uint32_t (*ProcessRead)(void* context, int cpu, uint32_t addr, uint32_t value, uint8_t size, uint8_t type);
		uint32_t (*ProcessWrite)(void* context, int cpu, uint32_t addr, uint32_t value, uint8_t size, uint8_t type);
	} SaturnGlueHost;

	typedef struct SaturnGlueOptions
	{
		const char* DiscPath; /* UTF-8 */
		const char* FirmwareFolder;
		int Region; /* SMPC_AREA_*, 0: the disc's */
		int Cartridge; /* SATURN_CART_* */
		int CacheMode; /* SATURN_CACHE_* */
		int Language; /* SMPC_RTC_LANG_* */
		int DateTime[6]; /* year, month (1 to 12), day, hour, minute, second */
		bool Multitap[2];
		bool UseJit;
	} SaturnGlueOptions;

	typedef struct SaturnGlueGameInfo
	{
		int Region; /* SMPC_AREA_* */
		bool IsPal;
		char ProductId[17];
		char Title[113];
		char Areas[17];
	} SaturnGlueGameInfo;

	typedef struct SaturnGlueFrame
	{
		const uint32_t* Pixels; /* $00RRGGBB */
		int Pitch; /* in pixels */
		int Lines; /* visible lines of the picture, twice as many when it's interlaced */
		bool Interlaced;
		/* Width of each line, with the borders: 330 (320 pixels and 2 borders), 352, 660, 704, or 4 for an empty line */
		const int32_t* LineWidths;
		const int16_t* Audio;
		int AudioCount; /* pairs of samples */
		int64_t Clocks; /* duration of the frame, in master clocks */
	} SaturnGlueFrame;

	void SaturnGlue_SetHost(const SaturnGlueHost* host);

	/* Reads the disc's header without touching the console. Returns false when the file can't be opened. */
	bool SaturnGlue_ReadDisc(const char* path, bool* isSaturn, SaturnGlueGameInfo* info);

	bool SaturnGlue_Load(const SaturnGlueOptions* options, SaturnGlueGameInfo* info);
	void SaturnGlue_Unload(void);
	void SaturnGlue_Reset(void);

	/* Returns false when a state was loaded by the debugger while the frame was running: nothing else of this frame must be used */
	bool SaturnGlue_RunFrame(SaturnGlueFrame* frame);

	void SaturnGlue_SetVideoOptions(int deinterlace, bool blendHorizontally, bool transparentMeshes);

	/* type: name of a device ("gamepad", "gun"...). data must stay valid. */
	void SaturnGlue_SetInput(int port, const char* type, uint8_t* data);

	/* Position of a light gun that points to a pixel of the last picture */
	void SaturnGlue_GetGunPosition(int x, int y, int width, int height, int16_t* gunX, int16_t* gunY);

	/* Puts a disc in the drive, or opens the drive (null). Returns false when the file can't be opened. */
	bool SaturnGlue_SetDisc(const char* path);

	/* swizzled: the bytes of each 16-bit word are swapped (offset ^ 1) */
	uint8_t* SaturnGlue_GetMemory(int id, uint32_t* size, bool* swizzled);

	/* Backup memory of the cartridge, null when there is none. The type of cartridge decides the extension of the file. */
	uint8_t* SaturnGlue_GetCartBackup(uint32_t* size, const char** extension, bool* swizzled);
	bool SaturnGlue_WasBackupWritten(void);
	bool SaturnGlue_WasCartBackupWritten(void);

	/* Returns the size of the state, 0 when it failed. *data is allocated with malloc(). */
	uint32_t SaturnGlue_SaveState(uint8_t** data);
	bool SaturnGlue_LoadState(const uint8_t* data, uint32_t size);

	/* Values written at each frame. size: 1, 2 or 4 bytes. isCondition: nothing is written, but the next cheat is only used when the
	 * memory has this value. */
	void SaturnGlue_ClearCheats(void);
	void SaturnGlue_AddCheat(uint32_t address, uint32_t value, uint8_t size, bool isCondition);

	/* ---- Implemented in SaturnDebug.inc, which is a part of ss.c ---- */

	/* Offset in *memory of what the main processors see at an address, -1 when it isn't memory */
	int32_t SaturnDebug_GetOffset(uint32_t addr, int* memory);
	/* Address of some memory for the main processors, -1 when they don't see it */
	int64_t SaturnDebug_GetAddress(int memory, uint32_t offset);

	uint8_t SaturnDebug_Read(int memory, uint32_t offset);

	/* Writes a byte without any effect on the console other than the new value: the processors' caches are updated, too */
	void SaturnDebug_Write(int memory, uint32_t offset, uint8_t value);

	/* Bytes that keep their value. */
	void SaturnDebug_SetFrozen(int memory, uint32_t offset, uint32_t count, bool frozen);
	void SaturnDebug_GetFrozen(int memory, uint32_t offset, uint32_t count, bool* out);
	/* After a state is loaded: the frozen bytes keep their new values */
	void SaturnDebug_RefreshFrozen(void);
	void SaturnDebug_ClearFrozen(void);

#ifdef __cplusplus
}
#endif
