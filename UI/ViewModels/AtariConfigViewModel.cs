using CommunityToolkit.Mvvm.ComponentModel;
using Mesen.Utilities;

namespace Mesen.ViewModels
{
	public partial class AtariConfigViewModel : DisposableViewModel
	{
		[ObservableProperty] public partial AtariConfigTab SelectedTab { get; set; } = 0;

		public Atari2600ConfigViewModel Atari2600 { get; }

		public AtariConfigViewModel()
		{
			Atari2600 = AddDisposable(new Atari2600ConfigViewModel());
		}
	}

	public enum AtariConfigTab
	{
		Atari2600
	}
}
