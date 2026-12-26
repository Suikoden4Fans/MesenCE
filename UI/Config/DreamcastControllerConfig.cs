using Mesen.Interop;
using Mesen.Localization;
using Mesen.ViewModels;
using System;
using System.Collections.Generic;
using System.Linq;

namespace Mesen.Config
{
	public class DreamcastControllerConfig : ControllerConfig
	{
		public new DreamcastKeyMapping Mapping1 { get => (DreamcastKeyMapping)_mapping1; set => _mapping1 = value; }
		public new DreamcastKeyMapping Mapping2 { get => (DreamcastKeyMapping)_mapping2; set => _mapping2 = value; }
		public new DreamcastKeyMapping Mapping3 { get => (DreamcastKeyMapping)_mapping3; set => _mapping3 = value; }
		public new DreamcastKeyMapping Mapping4 { get => (DreamcastKeyMapping)_mapping4; set => _mapping4 = value; }

		public DreamcastControllerConfig()
		{
			_mapping1 = new DreamcastKeyMapping();
			_mapping2 = new DreamcastKeyMapping();
			_mapping3 = new DreamcastKeyMapping();
			_mapping4 = new DreamcastKeyMapping();
		}
	}

	//Custom buttons of the mouse and the light gun (Core/Dreamcast/Input/DreamcastMouse.h, DreamcastLightGun.h)
	public class DreamcastKeyMapping : KeyMapping
	{
		public UInt16[]? MouseButtons { get; set; } = null;
		public UInt16[]? LightGunButtons { get; set; } = null;

		protected override UInt16[]? GetCustomButtons(ControllerType type)
		{
			return type switch {
				ControllerType.DreamcastMouse => MouseButtons,
				ControllerType.DreamcastLightGun => LightGunButtons,
				_ => null
			};
		}

		public override List<CustomKeyMapping> ToCustomKeys(ControllerType type, int mappingIndex)
		{
			UInt16[]? buttonMappings = GetCustomButtons(type);
			if(buttonMappings == null) {
				if(GetDefaultCustomKeys(type, null) != null) {
					if(mappingIndex == 0) {
						SetDefaultKeys(type, null);
					} else {
						ClearKeys(type);
					}
				}

				buttonMappings = GetCustomButtons(type);
				if(buttonMappings == null) {
					return new List<CustomKeyMapping>();
				}
			}

			return type switch {
				ControllerType.DreamcastMouse => Enum.GetValues<DreamcastMouseButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), buttonMappings, (int)val)).ToList(),
				ControllerType.DreamcastLightGun => Enum.GetValues<DreamcastLightGunButtons>().Select(val => new CustomKeyMapping(ResourceHelper.GetEnumText(val), buttonMappings, (int)val)).ToList(),
				_ => new()
			};
		}

		public override void ClearKeys(ControllerType type)
		{
			switch(type) {
				case ControllerType.DreamcastMouse: MouseButtons = new UInt16[3]; break;
				case ControllerType.DreamcastLightGun: LightGunButtons = new UInt16[8]; break;
				default: base.ClearKeys(type); break;
			}
		}

		public override UInt16[]? GetDefaultCustomKeys(ControllerType type, KeyPresetType? preset)
		{
			switch(type) {
				case ControllerType.DreamcastMouse:
					return new UInt16[3] {
						InputApi.GetKeyCode("Mouse Left"),
						InputApi.GetKeyCode("Mouse Right"),
						InputApi.GetKeyCode("Mouse Middle"),
					};

				case ControllerType.DreamcastLightGun:
					return new UInt16[8] {
						InputApi.GetKeyCode("Mouse Left"),
						InputApi.GetKeyCode("Mouse Right"),
						InputApi.GetKeyCode("Mouse Middle"),
						InputApi.GetKeyCode("Enter"),
						InputApi.GetKeyCode("Up Arrow"),
						InputApi.GetKeyCode("Down Arrow"),
						InputApi.GetKeyCode("Left Arrow"),
						InputApi.GetKeyCode("Right Arrow"),
					};

				default:
					return null;
			}
		}

		public override void SetDefaultKeys(ControllerType type, KeyPresetType? preset)
		{
			switch(type) {
				case ControllerType.DreamcastMouse: MouseButtons = GetDefaultCustomKeys(type, preset); break;
				case ControllerType.DreamcastLightGun: LightGunButtons = GetDefaultCustomKeys(type, preset); break;
				default: base.SetDefaultKeys(type, preset); break;
			}
		}
	}

	//Indexes match the CustomKeys order read by the core devices
	public enum DreamcastMouseButtons { Left, Right, Middle };
	public enum DreamcastLightGunButtons { Trigger, Reload, B, Start, Up, Down, Left, Right };
}
