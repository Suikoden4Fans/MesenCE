using Avalonia.Controls;
using Avalonia.Controls.Selection;
using Avalonia.Threading;
using CommunityToolkit.Mvvm.ComponentModel;
using DataBoxControl;
using Mesen.Config;
using Mesen.Debugger.Utilities;
using Mesen.Interop;
using Mesen.Localization;
using Mesen.Utilities;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Linq;
using System.Threading.Tasks;

namespace Mesen.Debugger.ViewModels;

public partial class MemorySearchViewModel : DisposableViewModel
{
	public MemorySearchConfig Config { get; }

	[ObservableProperty] public partial Enum[] AvailableMemoryTypes { get; set; } = Array.Empty<Enum>();

	[ObservableProperty] public partial MemoryType MemoryType { get; set; } = MemoryType.SnesMemory;
	[ObservableProperty] public partial MemorySearchFormat Format { get; set; } = MemorySearchFormat.Hex;
	[ObservableProperty] public partial MemorySearchValueSize ValueSize { get; set; } = MemorySearchValueSize.Byte;

	[ObservableProperty] public partial MemorySearchCompareTo CompareTo { get; set; } = MemorySearchCompareTo.PreviousSearchValue;
	[ObservableProperty] public partial MemorySearchOperator Operator { get; set; } = MemorySearchOperator.Equal;

	[ObservableProperty] public partial SelectionModel<MemoryAddressViewModel> Selection { get; set; } = new();
	[ObservableProperty] public partial SortState SortState { get; set; } = new();
	public List<int> ColumnWidths { get; } = ConfigManager.Config.Debug.MemorySearch.ColumnWidths;

	public MemoryAddressList ListData { get; }

	[ObservableProperty] public partial int SpecificAddress { get; set; } = 0;
	[ObservableProperty] public partial long SpecificValue { get; set; } = 0;

	[ObservableProperty] public partial bool IsValueHex { get; set; }

	[ObservableProperty] public partial string MinValue { get; set; } = "";
	[ObservableProperty] public partial string MaxValue { get; set; } = "";

	[ObservableProperty] public partial int MaxAddress { get; set; } = 0;

	[ObservableProperty] public partial bool IsUndoEnabled { get; set; } = false;
	[ObservableProperty] public partial bool IsSpecificValueEnabled { get; set; } = false;
	[ObservableProperty] public partial bool IsSpecificAddressEnabled { get; set; } = false;

	public MemorySearchValueType ValueType => new(ValueSize, Format);

	public int RowCount => _sortedAddresses?.Length ?? _lastSearchSnapshot.Length;
	public byte[] MemoryState => _memoryState;
	public byte[] PrevMemoryState => _prevMemoryState;
	public byte[] LastSearchSnapshot => _lastSearchSnapshot;

	//Above this size, the content of a ROM is only read when a search starts, not for each frame (up to 512 MB on the Nintendo DS)
	private const int MaxRefreshedRomSize = 0x800000;

	//The addresses found by the search, in ascending order and in the order of the list - null: all the addresses, in ascending order
	//These arrays (and the copies of the memory) are only replaced, never modified: the undo history and the thread that sorts use them
	private int[]? _addresses = null;
	private int[]? _sortedAddresses = null;
	private int _searchId = 0;

	private byte[] _lastSearchSnapshot = Array.Empty<byte>();

	private List<SearchHistory> _undoHistory = new();

	private byte[] _memoryState = Array.Empty<byte>();
	private byte[] _prevMemoryState = Array.Empty<byte>();

	private bool _isSorting;
	private bool _refreshAfterSort;

	public MemorySearchViewModel()
	{
		Config = ConfigManager.Config.Debug.MemorySearch;
		ListData = new(this);

		if(Design.IsDesignMode) {
			return;
		}

		OnGameLoaded();
		SortState.SetColumnSort("Address", ListSortDirection.Ascending, false);

		AddDisposable(this.ObserveProp([nameof(Operator), nameof(CompareTo), nameof(ValueSize), nameof(Format)], () => {
			IsSpecificValueEnabled = CompareTo == MemorySearchCompareTo.SpecificValue;
			IsSpecificAddressEnabled = CompareTo == MemorySearchCompareTo.SpecificAddress;

			//Keep the same bits (the text box also changes the value when it's past the new limits)
			long specificValue = ValueType.Convert(SpecificValue);
			IsValueHex = Format == MemorySearchFormat.Hex;
			MinValue = ValueType.MinValue.ToString();
			MaxValue = ValueType.MaxValue.ToString();
			SpecificValue = specificValue;
			RefreshList();
		}));

		AddDisposable(this.ObserveProp([nameof(SpecificValue), nameof(SpecificAddress)], () => {
			RefreshList();
		}));
	}

	partial void OnMemoryTypeChanged(MemoryType value)
	{
		ResetSearch();
	}

	public void SortCommand()
	{
		RefreshList();
	}

	public void OnGameLoaded()
	{
		AvailableMemoryTypes = Enum.GetValues<MemoryType>().Where(t => t.SupportsMemoryViewer() && !t.IsRelativeMemory() && DebugApi.GetMemorySize(t) > 0).Cast<Enum>().ToArray();
		MemoryType = EmuApi.GetRomInfo().ConsoleType.GetMainCpuType().GetSystemRamType();
		if(DebugApi.GetMemorySize(MemoryType) != _lastSearchSnapshot.Length) {
			//Same type of memory, but its size isn't the same in this game
			ResetSearch();
		}
	}

	public void RefreshData()
	{
		if(!MemoryType.IsRomMemory() || _memoryState.Length <= MaxRefreshedRomSize) {
			_prevMemoryState = _memoryState;
			_memoryState = DebugApi.GetMemoryState(MemoryType);
		}

		Dispatcher.UIThread.Post(() => {
			RefreshList();
		});
	}

	private void RefreshList()
	{
		if(Disposed) {
			return;
		}

		byte[] memoryState = _memoryState;
		byte[] prevMemoryState = _prevMemoryState;

		if(memoryState.Length != prevMemoryState.Length) {
			//Mismatching arrays - happens when changing game or mem type
			return;
		}

		if(_isSorting) {
			_refreshAfterSort = true;
			return;
		}

		int[]? addresses = _addresses;
		List<Tuple<string, ListSortDirection>> sortOrder = new(SortState.SortOrder);
		if(sortOrder.Count == 0 || (sortOrder.Count == 1 && sortOrder[0].Item2 == ListSortDirection.Ascending && sortOrder[0].Item1 == "Address")) {
			//The addresses are already in this order
			RefreshRows(addresses);
			return;
		}

		_isSorting = true;
		int searchId = _searchId;
		MemoryType memType = MemoryType;
		MemorySearchValueType valueType = ValueType;
		Task.Run(() => {
			int[]? sortedAddresses = addresses;
			try {
				sortedAddresses = addresses != null ? (int[])addresses.Clone() : Enumerable.Range(0, memoryState.Length).ToArray();
				Sort(sortedAddresses, sortOrder, memType, valueType, memoryState, prevMemoryState);
			} catch(OutOfMemoryException) {
				//Not enough memory to sort all the addresses of a big ROM
			}

			Dispatcher.UIThread.Post(() => {
				_isSorting = false;
				if(Disposed) {
					return;
				}

				if(searchId == _searchId) {
					RefreshRows(sortedAddresses);
				}
				if(searchId != _searchId || _refreshAfterSort) {
					_refreshAfterSort = false;
					RefreshList();
				}
			});
		});
	}

	private void RefreshRows(int[]? sortedAddresses)
	{
		_sortedAddresses = sortedAddresses;
		ListData.Refresh(RowCount);
	}

	private static void Sort(int[] addresses, List<Tuple<string, ListSortDirection>> sortOrder, MemoryType memType, MemorySearchValueType valueType, byte[] mem, byte[] prevMem)
	{
		AddressCounters[] counters = Array.Empty<AddressCounters>();
		foreach((string column, ListSortDirection order) in sortOrder) {
			if(column.Contains("Read") || column.Contains("Write") || column.Contains("Exec")) {
				//Only get counters if user sorted on a counter column
				counters = DebugApi.GetMemoryAccessCounts(memType);
				break;
			}
		}

		//The memory can be smaller than before if another game was loaded since the search
		AddressCounters GetCounters(int address) => address < counters.Length ? counters[address] : default;

		Dictionary<string, Func<int, int, int>> comparers = new() {
			{ "Address", (a, b) => a.CompareTo(b) },
			{ "Value", (a, b) => valueType.Read(mem, a).CompareTo(valueType.Read(mem, b)) },
			{ "PrevValue", (a, b) => valueType.Read(prevMem, a).CompareTo(valueType.Read(prevMem, b)) },
			{ "ReadCount", (a, b) => GetCounters(a).ReadCounter.CompareTo(GetCounters(b).ReadCounter) },
			{ "LastRead", (a, b) => -GetCounters(a).ReadStamp.CompareTo(GetCounters(b).ReadStamp) },
			{ "WriteCount", (a, b) => GetCounters(a).WriteCounter.CompareTo(GetCounters(b).WriteCounter) },
			{ "LastWrite", (a, b) => -GetCounters(a).WriteStamp.CompareTo(GetCounters(b).WriteStamp) },
			{ "ExecCount", (a, b) => GetCounters(a).ExecCounter.CompareTo(GetCounters(b).ExecCounter) },
			{ "LastExec", (a, b) => -GetCounters(a).ExecStamp.CompareTo(GetCounters(b).ExecStamp) },
		};

		SortHelper.SortArray(addresses, sortOrder, comparers, "Address");
	}

	public bool IsMatch(int address)
	{
		return IsMatch(address, _memoryState);
	}

	private bool IsMatch(int address, byte[] memoryState)
	{
		MemorySearchValueType valueType = ValueType;
		long value = valueType.Read(memoryState, address);

		long compareValue = CompareTo switch {
			MemorySearchCompareTo.PreviousSearchValue => valueType.Read(_lastSearchSnapshot, address),
			MemorySearchCompareTo.PreviousRefreshValue => valueType.Read(_prevMemoryState, address),
			MemorySearchCompareTo.SpecificAddress => valueType.Read(memoryState, SpecificAddress),
			MemorySearchCompareTo.SpecificValue => SpecificValue,
			_ => throw new Exception("Unsupported compare type")
		};

		return Operator switch {
			MemorySearchOperator.Equal => value == compareValue,
			MemorySearchOperator.NotEqual => value != compareValue,
			MemorySearchOperator.LessThan => value < compareValue,
			MemorySearchOperator.LessThanOrEqual => value <= compareValue,
			MemorySearchOperator.GreaterThan => value > compareValue,
			MemorySearchOperator.GreaterThanOrEqual => value >= compareValue,
			_ => throw new Exception("Unsupported operator")
		};
	}

	public string GetValueText(int address, byte[] memoryState)
	{
		MemorySearchValueType valueType = ValueType;
		return valueType.ToText(valueType.Read(memoryState, address));
	}

	/// <summary>Returns the address displayed by a row of the list</summary>
	public int GetAddress(int row)
	{
		return _sortedAddresses?[row] ?? row;
	}

	private void SetSearch(int[]? addresses, byte[] searchSnapshot)
	{
		_addresses = addresses;
		_sortedAddresses = addresses;
		_lastSearchSnapshot = searchSnapshot;
		_searchId++;
		RefreshList();
	}

	private void AddSearch(int[]? addresses, byte[] memoryState)
	{
		_undoHistory.Add(new SearchHistory(_addresses, _lastSearchSnapshot));
		IsUndoEnabled = true;
		SetMemoryState(memoryState);
		SetSearch(addresses, memoryState);
	}

	private void SetMemoryState(byte[] memoryState)
	{
		_prevMemoryState = memoryState;
		_memoryState = memoryState;
	}

	public void AddFilter()
	{
		byte[] memoryState = DebugApi.GetMemoryState(MemoryType);
		List<int> addresses = new();
		int count = _addresses?.Length ?? memoryState.Length;
		for(int i = 0; i < count; i++) {
			int address = _addresses?[i] ?? i;
			if(IsMatch(address, memoryState)) {
				addresses.Add(address);
			}
		}
		AddSearch(addresses.ToArray(), memoryState);
	}

	public void UpdateValues()
	{
		//Add an "empty" filter that only updates the "last values" that the next filter will be based on
		AddSearch(_addresses, DebugApi.GetMemoryState(MemoryType));
	}

	public void ResetSearch()
	{
		_undoHistory.Clear();
		IsUndoEnabled = false;

		byte[] memoryState = DebugApi.GetMemoryState(MemoryType);
		MaxAddress = Math.Max(0, memoryState.Length - 1);
		SetMemoryState(memoryState);
		SetSearch(null, memoryState);
	}

	public void Undo()
	{
		if(_undoHistory.Count > 0) {
			SearchHistory search = _undoHistory[^1];
			_undoHistory.RemoveAt(_undoHistory.Count - 1);
			IsUndoEnabled = _undoHistory.Count > 0;
			SetSearch(search.Addresses, search.SearchSnapshot);
		}
	}

	public void ResetCounters()
	{
		DebugApi.ResetMemoryAccessCounts();
		RefreshList();
	}

	private class SearchHistory
	{
		public int[]? Addresses;
		public byte[] SearchSnapshot;

		public SearchHistory(int[]? addresses, byte[] searchSnapshot)
		{
			Addresses = addresses;
			SearchSnapshot = searchSnapshot;
		}
	}
}

public class MemoryAddressList : VirtualList<MemoryAddressViewModel>, IDataBoxSearch
{
	private readonly MemorySearchViewModel _search;
	private readonly HashSet<MemoryAddressViewModel> _displayedRows = new();

	public MemoryAddressList(MemorySearchViewModel search) : base(i => new MemoryAddressViewModel(i, search))
	{
		_search = search;
	}

	public void Refresh(int count)
	{
		SetCount(count);
		foreach(MemoryAddressViewModel row in _displayedRows.ToArray()) {
			row.Update();
		}
	}

	public void SetDisplayed(MemoryAddressViewModel row, bool isDisplayed)
	{
		if(isDisplayed) {
			_displayedRows.Add(row);
		} else {
			_displayedRows.Remove(row);
		}
	}

	public int FindRow(string columnName, string text)
	{
		return columnName switch {
			"Address" => FindRow(address => address.ToString("X4"), text),
			"Value" => FindRow(address => _search.GetValueText(address, _search.MemoryState), text),
			"PrevValue" => FindRow(address => _search.GetValueText(address, _search.LastSearchSnapshot), text),
			_ => -1
		};
	}

	private int FindRow(Func<int, string> getText, string text)
	{
		for(int i = 0, len = Math.Min(Count, _search.RowCount); i < len; i++) {
			if(getText(_search.GetAddress(i)).StartsWith(text, StringComparison.OrdinalIgnoreCase)) {
				return i;
			}
		}
		return -1;
	}
}

public class MemoryAddressViewModel : INotifyPropertyChanged, IVirtualListItem
{
	private PropertyChangedEventHandler? _propertyChanged;
	public event PropertyChangedEventHandler? PropertyChanged
	{
		//Only the rows that are displayed have handlers, and only these have to be updated
		add
		{
			_propertyChanged += value;
			_search.ListData.SetDisplayed(this, true);
		}
		remove
		{
			_propertyChanged -= value;
			_search.ListData.SetDisplayed(this, _propertyChanged != null);
		}
	}

	private string _addressString = "";
	public string AddressString
	{
		get
		{
			UpdateFields();
			return _addressString;
		}
	}

	public string Value { get; set; } = "";
	public string PrevValue { get; set; } = "";

	public string ReadCount { get; set; } = "";
	public string WriteCount { get; set; } = "";
	public string ExecCount { get; set; } = "";

	public string LastRead { get; set; } = "";
	public string LastWrite { get; set; } = "";
	public string LastExec { get; set; } = "";

	public bool IsMatch { get; set; } = true;

	public int Index { get; }
	private MemorySearchViewModel _search;

	public MemoryAddressViewModel(int index, MemorySearchViewModel memorySearch)
	{
		Index = index;
		_search = memorySearch;
	}

	static private PropertyChangedEventArgs[] _args = new[] {
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.AddressString)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.Value)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.PrevValue)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.ReadCount)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.WriteCount)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.ExecCount)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.LastRead)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.LastWrite)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.LastExec)),
			new PropertyChangedEventArgs(nameof(MemoryAddressViewModel.IsMatch))
		};

	public void Update()
	{
		foreach(PropertyChangedEventArgs args in _args) {
			_propertyChanged?.Invoke(this, args);
		}
	}

	private void UpdateFields()
	{
		if(Index >= _search.RowCount) {
			return;
		}

		int address = _search.GetAddress(Index);
		_addressString = address.ToString("X4");

		byte[] prevData = _search.CompareTo == MemorySearchCompareTo.PreviousRefreshValue ? _search.PrevMemoryState : _search.LastSearchSnapshot;

		Value = _search.GetValueText(address, _search.MemoryState);
		PrevValue = _search.GetValueText(address, prevData);

		AddressCounters counters = DebugApi.GetMemoryAccessCounts((uint)address, 1, _search.MemoryType)[0];
		UInt64 masterClock = EmuApi.GetTimingInfo(_search.MemoryType.ToCpuType()).MasterClock;

		ReadCount = CodeTooltipHelper.FormatCount(counters.ReadCounter);
		WriteCount = CodeTooltipHelper.FormatCount(counters.WriteCounter);
		ExecCount = CodeTooltipHelper.FormatCount(counters.ExecCounter);

		LastRead = CodeTooltipHelper.FormatCount(masterClock - counters.ReadStamp, counters.ReadStamp);
		LastWrite = CodeTooltipHelper.FormatCount(masterClock - counters.WriteStamp, counters.WriteStamp);
		LastExec = CodeTooltipHelper.FormatCount(masterClock - counters.ExecStamp, counters.ExecStamp);

		IsMatch = _search.IsMatch(address);
	}
}

public enum MemorySearchCompareTo
{
	PreviousSearchValue,
	PreviousRefreshValue,
	SpecificValue,
	SpecificAddress
}

public enum MemorySearchOperator
{
	Equal,
	NotEqual,
	LessThan,
	GreaterThan,
	LessThanOrEqual,
	GreaterThanOrEqual,
}
