#include "pch.h"
#include "Dreamcast/Debugger/DreamcastDebugger.h"
#include "Dreamcast/DreamcastConsole.h"
#include "Dreamcast/Input/DreamcastController.h"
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

DreamcastDebugger::DreamcastDebugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (DreamcastConsole*)debugger->GetConsole();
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

DreamcastDebugger::~DreamcastDebugger()
{
	//Nothing stays frozen when the debugger's windows are closed
	if(_cpuType == CpuType::DreamcastSh4) {
		for(int i = 1; i < (int)DreamcastMemoryId::Count; i++) {
			_core->SetFrozen((DreamcastMemoryId)i, 0, UINT32_MAX, false);
		}
	}
}

void DreamcastDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

void DreamcastDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
}

void DreamcastDebugger::ProcessEndOfFrame()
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

void DreamcastDebugger::Run()
{
	_step.reset(new StepRequest());
	_stepFrameCount = 0;
}

void DreamcastDebugger::Step(int32_t stepCount, StepType type)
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
bool DreamcastDebugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xD0: type = MemoryType::DreamcastWorkRam; return true;
		case 0xD1: type = MemoryType::DreamcastVideoRam; return true;
		case 0xD2: type = MemoryType::DreamcastSoundRam; return true;
		case 0xD3: type = MemoryType::DreamcastFlash; return true;
		default: return false;
	}
}

void DreamcastDebugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(DreamcastConsole::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(DreamcastConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void DreamcastDebugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(DreamcastConsole::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(DreamcastConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures DreamcastDebugger::GetSupportedFeatures()
{
	//Other threads (save states...) also use this to know if the console is stopped at a place where everything can be changed
	DebuggerFeatures features = {};
	features.ChangeProgramCounter = AllowChangeProgramCounter;
	return features;
}

void DreamcastDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
}

uint32_t DreamcastDebugger::GetProgramCounter(bool getInstPc)
{
	return 0;
}

uint64_t DreamcastDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetClock();
}

BaseEventManager* DreamcastDebugger::GetEventManager()
{
	return nullptr;
}

IAssembler* DreamcastDebugger::GetAssembler()
{
	return nullptr;
}

CallstackManager* DreamcastDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* DreamcastDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* DreamcastDebugger::GetTraceLogger()
{
	return nullptr;
}

BaseState& DreamcastDebugger::GetState()
{
	return _cpuType == CpuType::DreamcastArm7 ? (BaseState&)_arm7State : (BaseState&)_sh4State;
}

void DreamcastDebugger::GetPpuState(BaseState& state)
{
	(DreamcastPpuState&)state = _console->GetState().Ppu;
}

void DreamcastDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	for(int i = 0; i < DreamcastInput::PortCount; i++) {
		shared_ptr<DreamcastController> controller = std::dynamic_pointer_cast<DreamcastController>(controlManager->GetControlDeviceByIndex(i));
		if(controller && inputOverrides[i].HasPressedButton()) {
			controller->SetBitValue(DreamcastController::Buttons::A, inputOverrides[i].A);
			controller->SetBitValue(DreamcastController::Buttons::B, inputOverrides[i].B);
			controller->SetBitValue(DreamcastController::Buttons::X, inputOverrides[i].X);
			controller->SetBitValue(DreamcastController::Buttons::Y, inputOverrides[i].Y);
			controller->SetBitValue(DreamcastController::Buttons::Start, inputOverrides[i].Start);
			controller->SetBitValue(DreamcastController::Buttons::Up, inputOverrides[i].Up);
			controller->SetBitValue(DreamcastController::Buttons::Down, inputOverrides[i].Down);
			controller->SetBitValue(DreamcastController::Buttons::Left, inputOverrides[i].Left);
			controller->SetBitValue(DreamcastController::Buttons::Right, inputOverrides[i].Right);
			controller->SetAnalogValue(DreamcastController::AnalogInput::TriggerL, inputOverrides[i].L ? 255 : 0);
			controller->SetAnalogValue(DreamcastController::AnalogInput::TriggerR, inputOverrides[i].R ? 255 : 0);
		}
	}
	controlManager->RefreshHubState();
}
