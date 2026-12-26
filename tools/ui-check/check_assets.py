#!/usr/bin/env python3
"""Check that the pictures used by the UI's code exist (Avalonia only finds out when a window opens).

  check_assets.py [ROOT]

- [IconFile("X")] on the menu actions: UI/Assets/X.png
- Assets/X.png in the C# and XAML files
- the icon of the debugger window of each processor that isn't the main one of its console:
  DebuggerWindowViewModel builds its name from the CpuType
"""
import pathlib
import re
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
ui = root / "UI"
used = {}


def use(name, source):
    used.setdefault(name, source)


for path in sorted(list(ui.rglob("*.cs")) + list(ui.rglob("*.axaml"))):
    if "obj" in path.parts or "bin" in path.parts:
        continue
    text = path.read_text(encoding="utf-8-sig")
    source = path.relative_to(root)
    for name in re.findall(r'\[IconFile\("([^"]+)"\)\]', text):
        use(name + ".png", source)
    for name in re.findall(r'Assets/([A-Za-z0-9_]+\.(?:png|ico))', text):
        use(name, source)

console_types = (ui / "Interop/ConsoleTypeExtensions.cs").read_text(encoding="utf-8-sig")
main_cpus = set(re.findall(r"ConsoleType\.\w+ => CpuType\.(\w+)", console_types))
menu = (ui / "ViewModels/MainMenuViewModel.cs").read_text(encoding="utf-8-sig")
for cpu in re.findall(r"DebuggerWindow\.GetOrOpenWindow\(CpuType\.(\w+)\)", menu):
    if cpu not in main_cpus or cpu == "Gameboy":
        use(cpu + "Debugger.png", "UI/ViewModels/MainMenuViewModel.cs")

missing = {name: source for name, source in used.items() if not (ui / "Assets" / name).exists()}
for name, source in missing.items():
    print(f"FAIL UI/Assets/{name} doesn't exist, used by {source}")
print(f"{len(used) - len(missing)}/{len(used)} pictures found")
sys.exit(1 if missing or not used else 0)
