#include "pch.h"
#include "Saturn/Debugger/SaturnDebugger.h"
#include "Saturn/Input/SaturnController.h"
#include "Saturn/SaturnConsole.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/ExpressionEvaluator.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

SaturnDebugger::SaturnDebugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (SaturnConsole*)debugger->GetConsole();
	_core = _console->GetCore();
	_cpuType = cpuType;
	_cpuMemoryType = DebugUtilities::GetCpuMemoryType(cpuType);

	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();
	_settings = _emu->GetSettings();

	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
}

SaturnDebugger::~SaturnDebugger()
{
	//Nothing stays frozen when the debugger's windows are closed
	if(_cpuType == CpuType::SaturnMaster) {
		for(int i = 1; i < (int)SaturnMemoryId::Count; i++) {
			_core->SetFrozen((SaturnMemoryId)i, 0, UINT32_MAX, false);
		}
	}
}

void SaturnDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

void SaturnDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
}

void SaturnDebugger::ProcessEndOfFrame()
{
	AllowChangeProgramCounter = true;
	InstructionProgress.CurrentCycle = 0;

	if(_stepFrameCount > 0) {
		_stepFrameCount--;
		if(_stepFrameCount == 0) {
			_step->Break(BreakSource::PpuStep);
		}
	}

	//The end of the frame counts as an instruction
	_step->ProcessCpuExec();

	if((int)_step->BreakNeeded) {
		_debugger->SleepUntilResume(_cpuType, _step->GetBreakSource());
	}
	if(_debugger->HasBreakRequest()) {
		_debugger->SleepUntilResume(_cpuType, BreakSource::Unspecified);
	}

	AllowChangeProgramCounter = false;
}

void SaturnDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepFrameCount = 0;
}

void SaturnDebugger::Step(int32_t stepCount, StepType type)
{
	StepRequest step(type);
	_stepFrameCount = 0;
	if(type == StepType::PpuFrame) {
		//Stops at the end of a frame, when the picture is complete
		_stepFrameCount = stepCount;
	} else {
		step.StepCount = stepCount;
	}
	_step.reset(new StepRequest(step));
}

//The memory viewer adds the start of an unused part of the processor's memory to say which memory it shows
//(see GetFreezeAddressOffset in UI/Interop/MemoryTypeExtensions.cs). Other addresses are those of the processor.
bool SaturnDebugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xD0: type = MemoryType::SaturnWorkRamHigh; return true;
		case 0xD1: type = MemoryType::SaturnWorkRamLow; return true;
		case 0xD2: type = MemoryType::SaturnVdp1Ram; return true;
		case 0xD3: type = MemoryType::SaturnVdp2Ram; return true;
		case 0xD4: type = MemoryType::SaturnColorRam; return true;
		case 0xD5: type = MemoryType::SaturnSoundRam; return true;
		case 0xD6: type = MemoryType::SaturnBackupRam; return true;
		case 0xD7: type = MemoryType::SaturnCartRam; return true;
		default: return false;
	}
}

void SaturnDebugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(SaturnConsole::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(SaturnConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void SaturnDebugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(SaturnConsole::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(SaturnConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures SaturnDebugger::GetSupportedFeatures()
{
	//Other threads (save states...) also use this to know if the console is stopped at a place where everything can be changed
	DebuggerFeatures features = {};
	features.ChangeProgramCounter = AllowChangeProgramCounter;
	return features;
}

void SaturnDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
}

uint32_t SaturnDebugger::GetProgramCounter(bool getInstPc)
{
	return 0;
}

uint64_t SaturnDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetClock();
}

BaseEventManager* SaturnDebugger::GetEventManager()
{
	return nullptr;
}

IAssembler* SaturnDebugger::GetAssembler()
{
	return nullptr;
}

CallstackManager* SaturnDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* SaturnDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* SaturnDebugger::GetTraceLogger()
{
	return nullptr;
}

BaseState& SaturnDebugger::GetState()
{
	return _cpuType == CpuType::SaturnM68k ? (BaseState&)_m68kState : (BaseState&)_sh2State;
}

void SaturnDebugger::GetPpuState(BaseState& state)
{
	(SaturnPpuState&)state = _console->GetState().Ppu;
}

void SaturnDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < 2; i++) {
		shared_ptr<SaturnController> controller = std::dynamic_pointer_cast<SaturnController>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(SaturnController::Buttons::A, inputOverrides[i].A);
			controller->SetBitValue(SaturnController::Buttons::B, inputOverrides[i].B);
			controller->SetBitValue(SaturnController::Buttons::C, inputOverrides[i].X);
			controller->SetBitValue(SaturnController::Buttons::X, inputOverrides[i].Y);
			controller->SetBitValue(SaturnController::Buttons::Y, inputOverrides[i].L);
			controller->SetBitValue(SaturnController::Buttons::Z, inputOverrides[i].R);
			controller->SetBitValue(SaturnController::Buttons::L, inputOverrides[i].U);
			controller->SetBitValue(SaturnController::Buttons::R, inputOverrides[i].D);
			controller->SetBitValue(SaturnController::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(SaturnController::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(SaturnController::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(SaturnController::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(SaturnController::Buttons::Right, inputOverrides[i].Right);
		}
	}
	controlManager->RefreshHubState();
}
