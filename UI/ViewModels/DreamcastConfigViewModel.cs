using Avalonia.Controls;
using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Config;
using Mesen.Utilities;
using System;

namespace Mesen.ViewModels
{
	public partial class DreamcastConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial DreamcastConfig Config { get; set; }
		[ObservableProperty] public partial DreamcastConfig OriginalConfig { get; set; }
		[ObservableProperty] public partial DreamcastConfigTab SelectedTab { get; set; } = 0;

		public Enum[] AvailableControllerTypes => new Enum[] {
			ControllerType.None,
			ControllerType.DreamcastController,
			ControllerType.DreamcastArcadeStick,
			ControllerType.DreamcastLightGun,
			ControllerType.DreamcastMouse,
		};

		public DreamcastConfigViewModel()
		{
			Config = ConfigManager.Config.Dreamcast;
			OriginalConfig = Config.Clone();

			if(Design.IsDesignMode) {
				return;
			}

			AddDisposable(ReactiveHelper.RegisterRecursiveObserver(Config, (s, e) => {
				Config.ApplyConfig();
				ConfigManager.Config.Video.ApplyConfig();
			}));
		}
	}

	public enum DreamcastConfigTab
	{
		General,
		Input,
		Video
	}
}
