#include "pch.h"
#include "NDS/Debugger/NdsDebugger.h"
#include "NDS/Debugger/NdsTraceLogger.h"
#include "NDS/Input/NdsController.h"
#include "NDS/NdsConsole.h"
#include "GBA/Debugger/GbaAssembler.h"
#include "GBA/Debugger/GbaCodeDataLogger.h"
#include "GBA/Debugger/GbaDisUtils.h"
#include "Debugger/BreakpointManager.h"
#include "Debugger/CallstackManager.h"
#include "Debugger/CodeDataLogger.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"
#include "Debugger/Disassembler.h"
#include "Debugger/DisassemblyInfo.h"
#include "Debugger/MemoryAccessCounter.h"
#include "Shared/BaseControlManager.h"
#include "Shared/Emulator.h"
#include "Shared/EmuSettings.h"
#include "Shared/MemoryOperationType.h"

NdsDebugger::NdsDebugger(Debugger* debugger, CpuType cpuType) : IDebugger(debugger->GetEmulator())
{
	_debugger = debugger;
	_emu = debugger->GetEmulator();
	_console = (NdsConsole*)debugger->GetConsole();
	_core = _console->GetCore();
	_cpuType = cpuType;
	_cpuMemoryType = DebugUtilities::GetCpuMemoryType(cpuType);

	_disassembler = debugger->GetDisassembler();
	_memoryAccessCounter = debugger->GetMemoryAccessCounter();
	_settings = _emu->GetSettings();

	_traceLogger.reset(new NdsTraceLogger(debugger, this, _console, cpuType));
	_callstackManager.reset(new CallstackManager(debugger, this));
	_breakpointManager.reset(new BreakpointManager(debugger, this, cpuType, nullptr));
	_step.reset(new StepRequest());
	_assembler.reset(new GbaAssembler(debugger->GetLabelManager()));
}

NdsDebugger::~NdsDebugger()
{
	//Nothing stays frozen when the debugger's windows are closed
	for(int i = 0; i < (int)NdsMemoryId::Count; i++) {
		_core->SetFrozen((NdsMemoryId)i, 0, UINT32_MAX, false);
	}
}

void NdsDebugger::Reset()
{
	_callstackManager->Clear();
	ResetPrevOpCode();
}

void NdsDebugger::ProcessInstruction()
{
	uint32_t pc;
	uint32_t opCode;
	bool thumb;
	_core->GetNextInstruction(NdsConsole::GetCpuId(_cpuType), pc, opCode, thumb);
	if(thumb) {
		ProcessInstruction<2>(pc, opCode);
	} else {
		ProcessInstruction<4>(pc, opCode);
	}
}

template<uint8_t accessWidth>
void NdsDebugger::ProcessInstruction(uint32_t pc, uint32_t opCode)
{
	uint8_t flags = accessWidth == 2 ? GbaCdlFlags::Thumb : 0;

	AddressInfo addressInfo = _console->GetAbsoluteAddress(pc, _cpuType);
	MemoryOperationInfo operation(pc, opCode, MemoryOperationType::ExecOpCode, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	InstructionProgress.StartCycle = _core->GetClock();

	if(addressInfo.Address >= 0) {
		_memoryAccessCounter->ProcessMemoryExec<accessWidth>(addressInfo, InstructionProgress.StartCycle);
		_disassembler->BuildCache(addressInfo, flags, _cpuType);
	}

	ProcessCallStackUpdates(addressInfo, pc);

	_prevFlags = flags;
	_prevOpCode = opCode;
	_prevProgramCounter = pc;

	_step->ProcessCpuExec();
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);

	if(_traceLogger->IsEnabled()) {
		NdsCpuState state = _console->GetCpuState(_cpuType);
		DisassemblyInfo disInfo = _disassembler->GetDisassemblyInfo(addressInfo, pc, _prevFlags, _cpuType);
		_traceLogger->Log(state, disInfo, operation, addressInfo);
	}
}

template<uint8_t accessWidth>
void NdsDebugger::ProcessRead(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;

	if(addressInfo.Address >= 0) {
		_memoryAccessCounter->ProcessMemoryRead<accessWidth>(addressInfo, _core->GetClock());
	}

	if(_traceLogger->IsEnabled()) {
		_traceLogger->LogNonExec(operation, addressInfo);
	}

	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);
}

template<uint8_t accessWidth>
void NdsDebugger::ProcessWrite(uint32_t addr, uint32_t value, MemoryOperationType type)
{
	AddressInfo addressInfo = _console->GetAbsoluteAddress(addr, _cpuType);
	MemoryOperationInfo operation(addr, value, type, _cpuMemoryType);
	InstructionProgress.LastMemOperation = operation;
	_debugger->ProcessBreakConditions<accessWidth>(_cpuType, *_step.get(), _breakpointManager.get(), operation, addressInfo);

	if(addressInfo.Address >= 0) {
		_disassembler->InvalidateCache(addressInfo, _cpuType);
		_memoryAccessCounter->ProcessMemoryWrite<accessWidth>(addressInfo, _core->GetClock());
	}

	if(_traceLogger->IsEnabled()) {
		_traceLogger->LogNonExec(operation, addressInfo);
	}
}

void NdsDebugger::Run()
{
	_step.reset(new StepRequest());
}

void NdsDebugger::Step(int32_t stepCount, StepType type)
{
	StepRequest step(type);

	switch(type) {
		case StepType::Step: step.StepCount = stepCount; break;
		case StepType::StepOut: step.BreakAddress = _callstackManager->GetReturnAddress(); break;
		case StepType::StepOver:
			if(GbaDisUtils::IsJumpToSub(_prevOpCode, _prevFlags)) {
				step.BreakAddress = _prevProgramCounter + GbaDisUtils::GetOpSize(_prevOpCode, _prevFlags);
			} else {
				//For any other instruction, step over is the same as step into
				step.StepCount = 1;
			}
			break;

		case StepType::SpecificScanline:
		case StepType::PpuFrame:
			//Stop at the end of the frame, see NdsConsole::RunFrame()
			step.StepCount = 1;
			break;
	}

	_step.reset(new StepRequest(step));
}

StepBackConfig NdsDebugger::GetStepBackConfig()
{
	return {
		_core->GetClock(),
		NdsCore::ClocksPerFrame / NdsConsole::ScanlineCount,
		NdsCore::ClocksPerFrame
	};
}

void NdsDebugger::ProcessCallStackUpdates(AddressInfo& destAddr, uint32_t destPc)
{
	if(GbaDisUtils::IsJumpToSub(_prevOpCode, _prevFlags) && destPc != _prevProgramCounter + GbaDisUtils::GetOpSize(_prevOpCode, _prevFlags)) {
		//New PC doesn't match the next instruction, so the call was (probably) done
		uint32_t returnPc = _prevProgramCounter + GbaDisUtils::GetOpSize(_prevOpCode, _prevFlags);
		AddressInfo src = _console->GetAbsoluteAddress(_prevProgramCounter, _cpuType);
		AddressInfo ret = _console->GetAbsoluteAddress(returnPc, _cpuType);
		_callstackManager->Push(src, _prevProgramCounter, destAddr, destPc, ret, returnPc, 0, StackFrameFlags::None);
	} else if(GbaDisUtils::IsUnconditionalJump(_prevOpCode, _prevFlags) || GbaDisUtils::IsConditionalJump(_prevOpCode, _prevFlags)) {
		if(destPc != _prevProgramCounter + GbaDisUtils::GetOpSize(_prevOpCode, _prevFlags)) {
			//Return instruction used, and PC doesn't match the next instruction, so the ret was (probably) taken (can be conditional)
			if(_callstackManager->IsReturnAddrMatch(destPc)) {
				//Only pop top of callstack if the address matches the expected address
				_callstackManager->Pop(destAddr, destPc, 0);
			}
		}

		if(_step->BreakAddress == (int64_t)destPc) {
			//If we're on the expected return address, break immediately (for step over/step out)
			_step->Break(BreakSource::CpuStep);
		}
	}
}

void NdsDebugger::ProcessInterrupt(uint32_t originalPc, uint32_t currentPc, bool forNmi)
{
	AddressInfo ret = _console->GetAbsoluteAddress(originalPc, _cpuType);
	AddressInfo dest = _console->GetAbsoluteAddress(currentPc, _cpuType);

	//If a call/return occurred just before IRQ, it needs to be processed now
	ProcessCallStackUpdates(ret, originalPc);
	ResetPrevOpCode();

	_callstackManager->Push(ret, originalPc, dest, currentPc, ret, originalPc, 0, StackFrameFlags::Irq);
	_step->ProcessNmiIrq(forNmi);
}

//The memory viewer adds the start of an unused part of the processor's memory to say which memory it shows
//(see GetFreezeAddressOffset in UI/Interop/MemoryTypeExtensions.cs). Other addresses are those of the processor.
bool NdsDebugger::GetFrozenRange(uint32_t start, uint32_t end, MemoryType& type, uint32_t& offset, uint32_t& count)
{
	count = end - start + 1;
	offset = start & 0x00FFFFFF;
	switch(start >> 24) {
		case 0xC0: type = MemoryType::NdsMainRam; return true;
		case 0xC1: type = MemoryType::NdsSharedWram; return true;
		case 0xC2: type = MemoryType::NdsArm7Wram; return true;
		case 0xC3: type = MemoryType::NdsItcm; return true;
		case 0xC4: type = MemoryType::NdsDtcm; return true;
		default: return false;
	}
}

void NdsDebugger::UpdateFrozenAddresses(uint32_t start, uint32_t end, bool freeze)
{
	//The emulation thread uses the lists that are changed here
	DebugBreakHelper helper(_debugger);

	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->SetFrozen(NdsConsole::GetMemoryId(type), offset, count, freeze);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		if(absAddr.Address >= 0) {
			_core->SetFrozen(NdsConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, freeze);
		}
	}
}

void NdsDebugger::GetFrozenState(uint32_t start, uint32_t end, bool* outState)
{
	MemoryType type;
	uint32_t offset;
	uint32_t count;
	if(GetFrozenRange(start, end, type, offset, count)) {
		_core->GetFrozen(NdsConsole::GetMemoryId(type), offset, count, outState);
		return;
	}

	for(uint64_t addr = start; addr <= end; addr++) {
		AddressInfo absAddr = _console->GetAbsoluteAddress((uint32_t)addr, _cpuType);
		outState[addr - start] = false;
		if(absAddr.Address >= 0) {
			_core->GetFrozen(NdsConsole::GetMemoryId(absAddr.Type), absAddr.Address, 1, &outState[addr - start]);
		}
	}
}

DebuggerFeatures NdsDebugger::GetSupportedFeatures()
{
	DebuggerFeatures features = {};
	features.RunToIrq = true;
	features.StepOver = true;
	features.StepOut = true;
	features.CallStack = true;
	features.ChangeProgramCounter = AllowChangeProgramCounter;
	return features;
}

void NdsDebugger::SetProgramCounter(uint32_t addr, bool updateDebuggerOnly)
{
	_prevOpCode = 0;
	_prevProgramCounter = addr;
}

uint32_t NdsDebugger::GetProgramCounter(bool getInstPc)
{
	if(getInstPc) {
		return _prevProgramCounter;
	}

	uint32_t pc;
	uint32_t opCode;
	bool thumb;
	_core->GetNextInstruction(NdsConsole::GetCpuId(_cpuType), pc, opCode, thumb);
	return pc;
}

uint64_t NdsDebugger::GetCpuCycleCount(bool forProfiler)
{
	return _core->GetClock();
}

void NdsDebugger::ResetPrevOpCode()
{
	_prevOpCode = 0;
}

uint8_t NdsDebugger::GetCpuFlags(uint32_t addr)
{
	uint32_t pc;
	uint32_t opCode;
	bool thumb;
	_core->GetNextInstruction(NdsConsole::GetCpuId(_cpuType), pc, opCode, thumb);
	return ((addr & 0x02) || thumb) ? GbaCdlFlags::Thumb : 0;
}

BaseEventManager* NdsDebugger::GetEventManager()
{
	return nullptr;
}

IAssembler* NdsDebugger::GetAssembler()
{
	return _assembler.get();
}

CallstackManager* NdsDebugger::GetCallstackManager()
{
	return _callstackManager.get();
}

BreakpointManager* NdsDebugger::GetBreakpointManager()
{
	return _breakpointManager.get();
}

ITraceLogger* NdsDebugger::GetTraceLogger()
{
	return _traceLogger.get();
}

void NdsDebugger::GetRomHeader(uint8_t* headerData, uint32_t& size)
{
	uint32_t romSize = 0;
	uint8_t* rom = _core->GetMemory(NdsMemoryId::PrgRom, romSize);
	size = std::min<uint32_t>(romSize, 0x170);
	memcpy(headerData, rom, size);
}

BaseState& NdsDebugger::GetState()
{
	_state = _console->GetCpuState(_cpuType);
	return _state;
}

void NdsDebugger::GetPpuState(BaseState& state)
{
	(NdsPpuState&)state = _console->GetState().Ppu;
}

void NdsDebugger::ProcessInputOverrides(DebugControllerState inputOverrides[8])
{
	BaseControlManager* controlManager = _console->GetControlManager();
	shared_ptr<NdsController> controller = std::dynamic_pointer_cast<NdsController>(controlManager->GetControlDeviceByIndex(0));
	if(controller && inputOverrides[0].HasPressedButton()) {
		controller->SetBitValue(NdsController::Buttons::A, inputOverrides[0].A);
		controller->SetBitValue(NdsController::Buttons::B, inputOverrides[0].B);
		controller->SetBitValue(NdsController::Buttons::X, inputOverrides[0].X);
		controller->SetBitValue(NdsController::Buttons::Y, inputOverrides[0].Y);
		controller->SetBitValue(NdsController::Buttons::L, inputOverrides[0].L);
		controller->SetBitValue(NdsController::Buttons::R, inputOverrides[0].R);
		controller->SetBitValue(NdsController::Buttons::Select, inputOverrides[0].Select);
		controller->SetBitValue(NdsController::Buttons::Start, inputOverrides[0].Start);
		controller->SetBitValue(NdsController::Buttons::Up, inputOverrides[0].Up);
		controller->SetBitValue(NdsController::Buttons::Down, inputOverrides[0].Down);
		controller->SetBitValue(NdsController::Buttons::Left, inputOverrides[0].Left);
		controller->SetBitValue(NdsController::Buttons::Right, inputOverrides[0].Right);
	}
	controlManager->RefreshHubState();
}

template void NdsDebugger::ProcessInstruction<2>(uint32_t pc, uint32_t opCode);
template void NdsDebugger::ProcessInstruction<4>(uint32_t pc, uint32_t opCode);

template void NdsDebugger::ProcessRead<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void NdsDebugger::ProcessRead<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void NdsDebugger::ProcessRead<4>(uint32_t addr, uint32_t value, MemoryOperationType type);

template void NdsDebugger::ProcessWrite<1>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void NdsDebugger::ProcessWrite<2>(uint32_t addr, uint32_t value, MemoryOperationType type);
template void NdsDebugger::ProcessWrite<4>(uint32_t addr, uint32_t value, MemoryOperationType type);
