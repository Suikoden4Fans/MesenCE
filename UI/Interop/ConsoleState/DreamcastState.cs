using System;
using System.Runtime.InteropServices;

namespace Mesen.Interop;

//Mirrors the structures in Core/Dreamcast/DreamcastTypes.h
public struct DreamcastSh4State : BaseState
{
	public UInt64 CycleCount;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] R;
	public UInt32 PC;
}

public struct DreamcastArm7State : BaseState
{
	public UInt64 CycleCount;
	[MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)]
	public UInt32[] R;
	public UInt32 CPSR;
	[MarshalAs(UnmanagedType.I1)] public bool Stopped;
}

public struct DreamcastPpuState : BaseState
{
	public UInt32 FrameCount;
	public UInt32 Scanline;
	public UInt32 Cycle;
}
