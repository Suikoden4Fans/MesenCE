//Checks the number boxes (MesenNumericTextBox), and the values and the list of the memory search window
using Avalonia.Threading;
using Mesen.Controls;
using Mesen.Debugger.Utilities;
using Mesen.Utilities;
using System;
using System.Collections.Generic;
using System.Linq;

int checks = 0;
int errors = 0;

void Check(string name, object? value, object? expected)
{
	checks++;
	if(!Equals(value, expected) && ++errors <= 20) {
		Console.WriteLine($"ERROR {name}: {value ?? "null"}, expected {expected ?? "null"}");
	}
}

void Run(string name, Action action)
{
	try {
		action();
	} catch(Exception ex) {
		Check(name, ex.GetType().Name + ": " + ex.Message, "no exception");
	}
}

//Values, for the types that the windows use, with limits that don't always fit in the type
Type[] types = [typeof(byte), typeof(sbyte), typeof(short), typeof(ushort), typeof(int), typeof(uint), typeof(long), typeof(ulong)];
(string? Min, string? Max)[] limits = [(null, null), (null, "0xFF"), (null, "0xFFFF"), (null, "0xFFFFFFFF"), ("0", "4294967295"), ("-2147483648", "2147483647"), ("-1", null), ("1", "9999")];
foreach(Type type in types) {
	decimal typeMin = Convert.ToDecimal(type.GetField("MinValue")!.GetValue(null));
	decimal typeMax = Convert.ToDecimal(type.GetField("MaxValue")!.GetValue(null));
	foreach((string? min, string? max) in limits) {
		decimal minValue = min != null ? decimal.Parse(min) : 0;
		decimal maxValue = max == null ? decimal.MaxValue : (max.StartsWith("0x") ? Convert.ToInt64(max, 16) : decimal.Parse(max));
		foreach(decimal value in new decimal[] { typeMin, -1, 0, 1, 99, 200, 40000, typeMax }.Where(v => v >= typeMin && v <= typeMax)) {
			Run($"{type.Name} {value} ({min} to {max})", () => {
				Box box = new(type) { Min = min, Max = max };
				box.Initialize();
				box.Set(50);
				box.Set(value);
				Check($"{type.Name} {value} ({min} to {max})", Convert.ToDecimal(box.Source), Math.Max(Math.Min(value, maxValue), minValue));
			});
		}
	}
}

//Memory search window: "specific value"
void SetType(Box box, MemorySearchValueType type)
{
	//Same order as in MemorySearchViewModel
	long value = type.Convert(Convert.ToInt64(box.Source));
	box.Hex = type.Format == MemorySearchFormat.Hex;
	box.Min = type.MinValue.ToString();
	box.Max = type.MaxValue.ToString();
	box.Set(value);
}

List<MemorySearchValueType> valueTypes = new();
foreach(MemorySearchValueSize size in Enum.GetValues<MemorySearchValueSize>()) {
	foreach(MemorySearchFormat format in Enum.GetValues<MemorySearchFormat>()) {
		valueTypes.Add(new(size, format));
	}
}

foreach(MemorySearchValueType type in valueTypes) {
	long[] numbers = [0, 1, 9, 10, 99, 127, 128, 200, 255, 256, 32767, 32768, 65535, 65536, 99999, 2147483647, 2147483648, 3818914561, 4294967295, -1, -5, -99, -128, -32768, -2147483648];
	foreach(long number in numbers.Where(n => n >= type.MinValue && n <= type.MaxValue)) {
		string name = $"typing {type.ToText(number)} ({type.Size}, {type.Format})";
		Run(name, () => {
			Box box = new(typeof(long));
			box.Initialize();
			SetType(box, type);
			box.Focus();
			box.Type(type.Format == MemorySearchFormat.Hex ? number.ToString("X") : number.ToString());
			Check(name, box.Source, number);
			box.LeaveFocus();
			Dispatcher.UIThread.Run();
			Check(name + ", then leaving the box", box.Source, number);
			Check(name + ", text", box.Text, type.ToText(number));

			//Other size or format: the value has the same bits, and the box shows it
			foreach(MemorySearchValueType newType in valueTypes) {
				SetType(box, newType);
				long expected = newType.Convert(number);
				Check($"{name}, changed to {newType.Size}, {newType.Format}", box.Source, expected);
				Check($"{name}, changed to {newType.Size}, {newType.Format}, text", box.Text, newType.ToText(expected));
				SetType(box, type);
				box.Set(number);
			}
		});
	}

	Run($"typing a number that is too big ({type.Size}, {type.Format})", () => {
		Box box = new(typeof(long));
		box.Initialize();
		SetType(box, type);
		box.Focus();
		box.Type(type.Format == MemorySearchFormat.Hex ? "FFFFFFFFFF" : "99999999999");
		Check($"typing a number that is too big ({type.Size}, {type.Format})", box.Source, type.MaxValue);
	});
}

//Values in the memory
Random random = new(1);
byte[] memory = new byte[4096];
random.NextBytes(memory);
foreach(MemorySearchValueType type in valueTypes) {
	bool signed = type.Format == MemorySearchFormat.Signed;
	(long min, long max) = type.Size switch {
		MemorySearchValueSize.Byte => signed ? (sbyte.MinValue, sbyte.MaxValue) : (0L, (long)byte.MaxValue),
		MemorySearchValueSize.Word => signed ? (short.MinValue, short.MaxValue) : (0L, (long)ushort.MaxValue),
		_ => signed ? (int.MinValue, int.MaxValue) : (0L, (long)uint.MaxValue)
	};
	Check($"minimum ({type.Size}, {type.Format})", type.MinValue, min);
	Check($"maximum ({type.Size}, {type.Format})", type.MaxValue, max);
	for(int i = 0; i < memory.Length; i++) {
		byte[] bytes = new byte[8];
		memory.AsSpan(i, Math.Min((int)type.Size, memory.Length - i)).CopyTo(bytes);
		long value = type.Size switch {
			MemorySearchValueSize.Byte => signed ? (sbyte)bytes[0] : bytes[0],
			MemorySearchValueSize.Word => signed ? BitConverter.ToInt16(bytes) : BitConverter.ToUInt16(bytes),
			_ => signed ? BitConverter.ToInt32(bytes) : BitConverter.ToUInt32(bytes)
		};
		Check($"value at {i} ({type.Size}, {type.Format})", type.Read(memory, i), value);
	}
}

//List of the addresses
int resets = 0;
VirtualList<Item> list = new(i => new Item(i));
list.CollectionChanged += (s, e) => resets++;
list.SetCount(4 * 1024 * 1024);
list.SetCount(4 * 1024 * 1024);
Check("list: number of updates", resets, 1);
Check("list: item", list[4000000].Index, 4000000);
Check("list: index of an item", list.IndexOf(new Item(4000000)), 4000000);
list.SetCount(3);
Check("list: items", string.Join(",", list.Select(i => i.Index)), "0,1,2");
Check("list: item after the end", list.Contains(new Item(3)), false);
try {
	_ = list[3];
	Check("list: exception after the end", false, true);
} catch(ArgumentOutOfRangeException) {
}

Console.WriteLine($"Number boxes and memory search: {checks} checks, {errors} errors");
return errors == 0 ? 0 : 1;

class Item(int index) : IVirtualListItem
{
	public int Index { get; } = index;
}

//A number box with a two-way binding to a property of the given type: like with Avalonia, what the box writes is converted
//to this type, and is then read again by the box
class Box : MesenNumericTextBox
{
	private readonly Type _type;
	public object Source { get; private set; }

	public Box(Type type)
	{
		_type = type;
		Source = Convert.ChangeType(0, type);
		Value = (IComparable)Source;
		PropertyChanged += property => {
			if(property == ValueProperty) {
				Source = Convert.ChangeType(Value, _type);
				Value = (IComparable)Source;
			}
		};
	}

	public void Set(object value)
	{
		Value = (IComparable)Convert.ChangeType(value, _type);
		Dispatcher.UIThread.Run();
	}
}
