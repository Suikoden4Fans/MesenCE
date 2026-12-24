using System;

namespace Mesen.Interop
{
	public static class ConsoleTypeExtensions
	{
		public static CpuType GetMainCpuType(this ConsoleType type)
		{
			return type switch {
				ConsoleType.Snes => CpuType.Snes,
				ConsoleType.Nes => CpuType.Nes,
				ConsoleType.Gameboy => CpuType.Gameboy,
				ConsoleType.PcEngine => CpuType.Pce,
				ConsoleType.Sms => CpuType.Sms,
				ConsoleType.Gba => CpuType.Gba,
				ConsoleType.Ws => CpuType.Ws,
				ConsoleType.Md => CpuType.MdM68k,
				ConsoleType.Atari => CpuType.Atari,
				_ => throw new Exception("Invalid type")
			};
		}

		public static bool SupportsCheats(this ConsoleType type)
		{
			return type switch {
				ConsoleType.Gba => false,
				ConsoleType.Ws => false,
				_ => true
			};
		}

		public static bool HasTilemapsAndSprites(this ConsoleType type)
		{
			//These consoles have no tile maps or sprite tables: games draw the objects line by line
			return type != ConsoleType.Atari;
		}
	}
}
