#pragma once
#include "pch.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/BaseEventManager.h"
#include "Utilities/SimpleLock.h"

enum class DebugEventType;
struct DebugEventInfo;
class AtariCpu;
class AtariTia;
class AtariConsole;
class Debugger;

struct AtariEventViewerConfig : public BaseEventViewerConfig
{
	EventViewerCategoryCfg Irq;
	EventViewerCategoryCfg Nmi;
	EventViewerCategoryCfg MarkedBreakpoints;

	EventViewerCategoryCfg TiaSyncWrite;
	EventViewerCategoryCfg TiaColorWrite;
	EventViewerCategoryCfg TiaPlayfieldWrite;
	EventViewerCategoryCfg TiaObjectWrite;
	EventViewerCategoryCfg TiaPositionWrite;
	EventViewerCategoryCfg TiaAudioWrite;
	EventViewerCategoryCfg TiaRead;

	EventViewerCategoryCfg RiotWrite;
	EventViewerCategoryCfg RiotRead;

	bool ShowPreviousFrameEvents;
};

class AtariEventManager final : public BaseEventManager
{
private:
	static constexpr int ScanlineWidth = 228 * 2;

	AtariEventViewerConfig _config = {};

	AtariTia* _tia = nullptr;
	AtariCpu* _cpu = nullptr;
	AtariConsole* _console = nullptr;
	Debugger* _debugger = nullptr;

	uint32_t _scanlineCount = 262;
	uint32_t _screenHeight = 228;
	uint32_t _firstVisibleLine = 23;
	uint16_t* _ppuBuffer = nullptr;

protected:
	bool ShowPreviousFrameEvents() override;
	void ConvertScanlineCycleToRowColumn(int32_t& x, int32_t& y) override;
	void DrawScreen(uint32_t* buffer) override;

public:
	AtariEventManager(Debugger* debugger, AtariConsole* console, AtariCpu* cpu, AtariTia* tia);
	~AtariEventManager();

	void AddEvent(DebugEventType type, MemoryOperationInfo& operation, int32_t breakpointId = -1) override;
	void AddEvent(DebugEventType type) override;

	EventViewerCategoryCfg GetEventConfig(DebugEventInfo& evt) override;

	uint32_t TakeEventSnapshot(bool forAutoRefresh) override;
	DebugEventInfo GetEvent(uint16_t y, uint16_t x) override;

	FrameInfo GetDisplayBufferSize() override;
	void SetConfiguration(BaseEventViewerConfig& config) override;
};
