#include "pch.h"
#include "Atari/Debugger/AtariEventManager.h"
#include "Atari/AtariConsole.h"
#include "Atari/AtariCpu.h"
#include "Atari/AtariDefaultVideoFilter.h"
#include "Atari/AtariTia.h"
#include "Debugger/BaseEventManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/DebugTypes.h"
#include "Debugger/Debugger.h"

AtariEventManager::AtariEventManager(Debugger* debugger, AtariConsole* console, AtariCpu* cpu, AtariTia* tia)
{
	_debugger = debugger;
	_console = console;
	_cpu = cpu;
	_tia = tia;

	_ppuBuffer = new uint16_t[AtariTia::ScreenWidth * AtariTia::MaxScreenHeight];
	memset(_ppuBuffer, 0, AtariTia::ScreenWidth * AtariTia::MaxScreenHeight * sizeof(uint16_t));
}

AtariEventManager::~AtariEventManager()
{
	delete[] _ppuBuffer;
}

void AtariEventManager::AddEvent(DebugEventType type, MemoryOperationInfo& operation, int32_t breakpointId)
{
	DebugEventInfo evt = {};
	evt.Type = type;
	evt.Flags = (uint32_t)EventFlags::ReadWriteOp;
	evt.Operation = operation;
	evt.Scanline = _tia->GetScanline();
	evt.Cycle = _tia->GetCycle();
	evt.BreakpointId = breakpointId;
	evt.DmaChannel = -1;
	evt.ProgramCounter = _debugger->GetProgramCounter(CpuType::Atari, true);
	_debugEvents.push_back(evt);
}

void AtariEventManager::AddEvent(DebugEventType type)
{
	DebugEventInfo evt = {};
	evt.Type = type;
	evt.Scanline = _tia->GetScanline();
	evt.Cycle = _tia->GetCycle();
	evt.BreakpointId = -1;
	evt.DmaChannel = -1;
	evt.ProgramCounter = _cpu->GetState().PC;
	_debugEvents.push_back(evt);
}

DebugEventInfo AtariEventManager::GetEvent(uint16_t y, uint16_t x)
{
	auto lock = _lock.AcquireSafe();

	x /= 2; //convert to cycle value
	y /= 2; //convert to scanline value

	//Search without including larger background color first
	for(DebugEventInfo& evt : _sentEvents) {
		if(evt.Cycle == x && evt.Scanline == y) {
			return evt;
		}
	}

	//If no exact match, extend to the background color
	for(int i = (int)_sentEvents.size() - 1; i >= 0; i--) {
		DebugEventInfo& evt = _sentEvents[i];
		if(std::abs((int)evt.Cycle - (int)x) <= 1 && std::abs((int)evt.Scanline - (int)y) <= 1) {
			return evt;
		}
	}

	DebugEventInfo empty = {};
	empty.ProgramCounter = 0xFFFFFFFF;
	return empty;
}

bool AtariEventManager::ShowPreviousFrameEvents()
{
	return _config.ShowPreviousFrameEvents;
}

void AtariEventManager::SetConfiguration(BaseEventViewerConfig& config)
{
	_config = (AtariEventViewerConfig&)config;
}

EventViewerCategoryCfg AtariEventManager::GetEventConfig(DebugEventInfo& evt)
{
	switch(evt.Type) {
		default: return {};
		case DebugEventType::Breakpoint: return _config.MarkedBreakpoints;
		case DebugEventType::Irq: return _config.Irq;
		case DebugEventType::Nmi: return _config.Nmi;
		case DebugEventType::Register: break;
	}

	bool isRead = evt.Operation.Type == MemoryOperationType::Read;
	uint16_t addr = (uint16_t)evt.Operation.Address;
	if(addr & 0x80) {
		return isRead ? _config.RiotRead : _config.RiotWrite;
	} else if(isRead) {
		return _config.TiaRead;
	}

	using namespace AtariTiaReg;
	switch(addr & 0x3F) {
		case VSYNC:
		case VBLANK:
		case WSYNC:
		case RSYNC:
			return _config.TiaSyncWrite;

		case COLUP0:
		case COLUP1:
		case COLUPF:
		case COLUBK:
			return _config.TiaColorWrite;

		case CTRLPF:
		case PF0:
		case PF1:
		case PF2:
			return _config.TiaPlayfieldWrite;

		case RESP0:
		case RESP1:
		case RESM0:
		case RESM1:
		case RESBL:
		case HMP0:
		case HMP1:
		case HMM0:
		case HMM1:
		case HMBL:
		case HMOVE:
		case HMCLR:
			return _config.TiaPositionWrite;

		case AUDC0:
		case AUDC1:
		case AUDF0:
		case AUDF1:
		case AUDV0:
		case AUDV1:
			return _config.TiaAudioWrite;

		case NUSIZ0:
		case NUSIZ1:
		case REFP0:
		case REFP1:
		case GRP0:
		case GRP1:
		case ENAM0:
		case ENAM1:
		case ENABL:
		case VDELP0:
		case VDELP1:
		case VDELBL:
		case RESMP0:
		case RESMP1:
		case CXCLR:
			return _config.TiaObjectWrite;

		default: return {};
	}
}

void AtariEventManager::ConvertScanlineCycleToRowColumn(int32_t& x, int32_t& y)
{
	y *= 2;
	x *= 2;
}

uint32_t AtariEventManager::TakeEventSnapshot(bool forAutoRefresh)
{
	DebugBreakHelper breakHelper(_debugger);
	auto lock = _lock.AcquireSafe();

	uint16_t cycle = _tia->GetCycle();
	uint16_t scanline = _tia->GetScanline();
	_screenHeight = _tia->GetScreenHeight();
	_firstVisibleLine = _tia->GetFirstVisibleLine();

	//Lines the beam already drew in this frame, followed by the previous frame's
	uint32_t drawnLines = scanline > _firstVisibleLine ? std::min<uint32_t>(scanline - _firstVisibleLine, _screenHeight) : 0;
	uint32_t offset = drawnLines * AtariTia::ScreenWidth;
	memcpy(_ppuBuffer, _tia->GetScreenBuffer(false), offset * sizeof(uint16_t));
	memcpy(_ppuBuffer + offset, _tia->GetScreenBuffer(true) + offset, (AtariTia::ScreenWidth * _screenHeight - offset) * sizeof(uint16_t));

	_snapshotCurrentFrame = _debugEvents;
	_snapshotPrevFrame = _prevDebugEvents;
	_snapshotScanline = scanline;
	_snapshotCycle = cycle;
	_forAutoRefresh = forAutoRefresh;
	_scanlineCount = std::max<uint32_t>(_tia->GetLinesLastFrame(), _firstVisibleLine + _screenHeight);
	return _scanlineCount;
}

FrameInfo AtariEventManager::GetDisplayBufferSize()
{
	FrameInfo size;
	size.Width = AtariEventManager::ScanlineWidth;
	size.Height = _scanlineCount * 2;
	return size;
}

void AtariEventManager::DrawScreen(uint32_t* buffer)
{
	AtariTvSystem tvSystem = _console->GetTvSystem();
	for(uint32_t y = 0; y < _screenHeight * 2; y++) {
		uint32_t* row = buffer + (_firstVisibleLine * 2 + y) * ScanlineWidth + AtariTia::HblankClocks * 2;
		uint16_t* src = _ppuBuffer + (y >> 1) * AtariTia::ScreenWidth;
		for(uint32_t x = 0; x < AtariTia::ScreenWidth; x++) {
			row[x] = 0xFF000000 | AtariDefaultVideoFilter::GetColor(tvSystem, (uint8_t)src[x]);
		}
	}
}
