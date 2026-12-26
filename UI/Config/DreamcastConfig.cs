using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Interop;
using System.Runtime.InteropServices;

namespace Mesen.Config;

public partial class DreamcastConfig : BaseConfig<DreamcastConfig>
{
	[ObservableProperty] public partial ConsoleOverrideConfig ConfigOverrides { get; set; } = new();

	[ObservableProperty] public partial DreamcastControllerConfig Port1 { get; set; } = new();
	[ObservableProperty] public partial DreamcastControllerConfig Port2 { get; set; } = new();
	[ObservableProperty] public partial DreamcastControllerConfig Port3 { get; set; } = new();
	[ObservableProperty] public partial DreamcastControllerConfig Port4 { get; set; } = new();

	[ObservableProperty] public partial DreamcastRegion Region { get; set; } = DreamcastRegion.Auto;
	[ObservableProperty] public partial DreamcastTvStandard TvStandard { get; set; } = DreamcastTvStandard.Auto;
	[ObservableProperty] public partial DreamcastLanguage Language { get; set; } = DreamcastLanguage.English;
	[ObservableProperty] public partial DreamcastCable Cable { get; set; } = DreamcastCable.Composite;
	[ObservableProperty] public partial DreamcastBios Bios { get; set; } = DreamcastBios.Auto;

	[ObservableProperty] public partial DreamcastResolution Resolution { get; set; } = DreamcastResolution.Native;
	[ObservableProperty] public partial DreamcastTextureFilter TextureFiltering { get; set; } = DreamcastTextureFilter.Default;
	[ObservableProperty] public partial DreamcastAnisotropicFilter AnisotropicFiltering { get; set; } = DreamcastAnisotropicFilter.Disabled;

	[ObservableProperty] public partial bool AccurateTransparency { get; set; } = false;
	[ObservableProperty] public partial bool AccuratePicture { get; set; } = false;
	[ObservableProperty] public partial bool Widescreen { get; set; } = false;
	[ObservableProperty] public partial bool ShowMemoryCardScreen { get; set; } = false;
	[ObservableProperty] public partial bool Vibration { get; set; } = true;

	public void ApplyConfig()
	{
		ConfigApi.SetDreamcastConfig(new InteropDreamcastConfig() {
			Port1 = Port1.ToInterop(),
			Port2 = Port2.ToInterop(),
			Port3 = Port3.ToInterop(),
			Port4 = Port4.ToInterop(),

			Region = Region,
			TvStandard = TvStandard,
			Language = Language,
			Cable = Cable,
			Bios = Bios,

			Resolution = Resolution,
			TextureFiltering = TextureFiltering,
			AnisotropicFiltering = AnisotropicFiltering,

			AccurateTransparency = AccurateTransparency,
			AccuratePicture = AccuratePicture,
			Widescreen = Widescreen,
			ShowMemoryCardScreen = ShowMemoryCardScreen,
			Vibration = Vibration,
		});
	}

	internal void InitializeDefaults(DefaultKeyMappingType defaultMappings)
	{
		Port1.InitDefaults<DreamcastKeyMapping>(defaultMappings, ControllerType.DreamcastController);
	}
}

//Mirrors DreamcastConfig in Core/Shared/SettingTypes.h
[StructLayout(LayoutKind.Sequential)]
public struct InteropDreamcastConfig
{
	public InteropControllerConfig Port1;
	public InteropControllerConfig Port2;
	public InteropControllerConfig Port3;
	public InteropControllerConfig Port4;

	public DreamcastRegion Region;
	public DreamcastTvStandard TvStandard;
	public DreamcastLanguage Language;
	public DreamcastCable Cable;
	public DreamcastBios Bios;

	public DreamcastResolution Resolution;
	public DreamcastTextureFilter TextureFiltering;
	public DreamcastAnisotropicFilter AnisotropicFiltering;

	[MarshalAs(UnmanagedType.I1)] public bool AccurateTransparency;
	[MarshalAs(UnmanagedType.I1)] public bool AccuratePicture;
	[MarshalAs(UnmanagedType.I1)] public bool Widescreen;
	[MarshalAs(UnmanagedType.I1)] public bool ShowMemoryCardScreen;
	[MarshalAs(UnmanagedType.I1)] public bool Vibration;
}

public enum DreamcastRegion
{
	Japan = 0,
	America = 1,
	Europe = 2,
	Auto = 3
}

public enum DreamcastTvStandard
{
	Ntsc = 0,
	Pal = 1,
	PalM = 2,
	PalN = 3,
	Auto = 4
}

public enum DreamcastLanguage
{
	Japanese = 0,
	English = 1,
	German = 2,
	French = 3,
	Spanish = 4,
	Italian = 5
}

public enum DreamcastCable
{
	Vga = 0,
	Rgb = 1,
	Composite = 2
}

public enum DreamcastBios
{
	Auto = 0,
	BuiltIn = 1,
	Console = 2
}

public enum DreamcastResolution
{
	Native = 1,
	X2 = 2,
	X3 = 3,
	X4 = 4,
	X6 = 6
}

public enum DreamcastTextureFilter
{
	Default = 0,
	Nearest = 1,
	Linear = 2
}

public enum DreamcastAnisotropicFilter
{
	Disabled = 1,
	X2 = 2,
	X4 = 4,
	X8 = 8,
	X16 = 16
}
