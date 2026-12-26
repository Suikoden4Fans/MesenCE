//Included by check.cpp

class FeatureChecks final
{
private:
	int _failures = 0;
	fs::path _folder;
	fs::path _home;
	TestKeyManager _keys;

	void Check(string name, bool passed)
	{
		std::cout << (passed ? "ok   " : "FAIL ") << name << std::endl;
		_failures += passed ? 0 : 1;
	}

	bool Load(TestConsole& test, string file, bool startThread = false)
	{
		bool loaded = test.Load(_folder / file, startThread);
		if(!loaded) {
			Check(file + ": not loaded", false);
		}
		return loaded;
	}

	//Runs until the program has read all its controllers twice: it needs several frames for the memory cards
	static void RunLoops(TestConsole& test, uint32_t count = 2)
	{
		uint32_t start = test.GetResult(0);
		for(int i = 0; i < 100 && test.GetResult(0) - start < count; i++) {
			test.Run(1);
		}
	}

	//Results of the "input" program for one controller (see tests/Dreamcast/src/main.c)
	static uint32_t GetPort(TestConsole& test, int port, int index) { return test.GetResult(16 + port * 16 + index); }

	void CheckControllers()
	{
		static constexpr std::pair<int, uint32_t> buttons[] = {
			{ DreamcastController::Up, 0x10 },
			{ DreamcastController::Down, 0x20 },
			{ DreamcastController::Left, 0x40 },
			{ DreamcastController::Right, 0x80 },
			{ DreamcastController::Start, 0x08 },
			{ DreamcastController::A, 0x04 },
			{ DreamcastController::B, 0x02 },
			{ DreamcastController::X, 0x400 },
			{ DreamcastController::Y, 0x200 },
			{ DreamcastController::Z, 0x100 },
			{ DreamcastController::C, 0x01 },
		};

		TestConsole test;
		test.GetConfig().Port2.Type = ControllerType::DreamcastController;
		test.GetConfig().Port3.Type = ControllerType::DreamcastArcadeStick;
		test.GetConfig().Port4.Type = ControllerType::DreamcastController;
		test.GetConfig().Vibration = false;
		if(!Load(test, "input.elf")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(20);

		bool ok = true;
		auto getButtons = [&](int port) { return ~GetPort(test, port, 1) & 0xFFFF; };
		for(int port = 0; port < 4; port++) {
			ok &= GetPort(test, port, 0) == 0x01000000 && getButtons(port) == 0;
			for(auto [button, bit] : buttons) {
				bool hasButton = port == 2 || button < DreamcastController::Z;
				input.Buttons[port] = 1 << button;
				RunLoops(test);
				for(int other = 0; other < 4; other++) {
					if(getButtons(other) != (other == port && hasButton ? bit : 0)) {
						std::cout << "  port " << (port + 1) << ", button " << button << ", controller " << (other + 1) << ": " << HexUtilities::ToHex32(getButtons(other)) << "\n";
						ok = false;
					}
				}
			}
			input.Buttons[port] = 0;
			RunLoops(test);
		}
		Check("buttons of 4 controllers", ok);

		//Stick: 0 to 255, 128 in the middle. Triggers: 0 to 255
		ok = true;
		static constexpr int positions[] = { -127, -64, -1, 0, 1, 64, 127 };
		static constexpr int triggers[] = { 0, 1, 77, 128, 255 };
		for(int port : { 0, 1, 3 }) {
			for(int i = 0; i < 7; i++) {
				int x = positions[i];
				int y = std::abs(x) == 127 ? 0 : positions[1 + (i * 3 + 1) % 5];
				int left = triggers[i % 5];
				int right = triggers[(i * 2 + 1) % 5];
				int values[] = { x, y, left, right };
				std::copy(values, values + 4, input.Analog[port]);
				RunLoops(test);
				uint32_t stick = GetPort(test, port, 2);
				uint32_t pressed = GetPort(test, port, 1);
				if(std::abs((int)(stick & 0xFF) - (x + 128)) > 1 || std::abs((int)(stick >> 8 & 0xFF) - (y + 128)) > 1 || (int)(pressed >> 16 & 0xFF) != right || (int)(pressed >> 24) != left) {
					std::cout << "  port " << (port + 1) << ", " << x << "," << y << "," << left << "," << right << ": " << HexUtilities::ToHex32(stick) << " " << HexUtilities::ToHex32(pressed) << "\n";
					ok = false;
				}
			}
			std::fill_n(input.Analog[port], 4, 0);
		}
		Check("sticks and triggers", ok);

		//Nothing connected
		test.GetConfig().Port2.Type = ControllerType::None;
		test.Run(5);
		ok = GetPort(test, 0, 0) == 0x01000000 && GetPort(test, 1, 0) == 0 && GetPort(test, 2, 0) == 0x01000000;
		test.GetConfig().Port2.Type = ControllerType::DreamcastController;
		test.Run(5);
		ok &= GetPort(test, 1, 0) == 0x01000000 && getButtons(1) == 0;
		Check("controller connected and disconnected", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	void CheckKeys()
	{
		TestConsole test;
		KeyMapping& mapping = test.GetConfig().Port1.Keys.Mapping1;
		mapping.Up = 1;
		mapping.Down = 2;
		mapping.Left = 3;
		mapping.Right = 4;
		mapping.Start = 5;
		mapping.A = 6;
		mapping.B = 7;
		mapping.X = 8;
		mapping.Y = 9;
		mapping.L = 10;
		mapping.R = 11;
		mapping.U = 12;
		mapping.D = 13;
		mapping.Select = 14;
		mapping.GenericKey1 = 15;
		mapping.TurboA = 16;
		test.GetConfig().Port1.Keys.TurboSpeed = 2;

		//The gamepad's keys: see TestKeyManager
		KeyMapping& gamepad = test.GetConfig().Port1.Keys.Mapping2;
		gamepad.U = 100;
		gamepad.D = 101;
		gamepad.Select = 102;
		gamepad.GenericKey1 = 103;
		gamepad.L = 104;
		gamepad.R = 105;
		KeyMapping& joystick = test.GetConfig().Port1.Keys.Mapping3;
		joystick.U = 110;
		joystick.D = 111;
		joystick.Select = 112;
		joystick.GenericKey1 = 113;
		if(!Load(test, "input.elf")) {
			return;
		}
		test.Run(20);

		struct State
		{
			uint32_t Buttons;
			int X;
			int Y;
			int Left;
			int Right;
		};
		auto press = [&](std::set<uint16_t> keys) {
			_keys.PressedKeys = keys;
			RunLoops(test);
			uint32_t first = GetPort(test, 0, 1);
			uint32_t second = GetPort(test, 0, 2);
			return State { ~first & 0xFFFF, (int)(second & 0xFF) - 128, (int)(second >> 8 & 0xFF) - 128, (int)(first >> 24), (int)(first >> 16 & 0xFF) };
		};
		auto isNear = [](int value, int expected) { return std::abs(value - expected) <= 3; //In diagonal, the stick can't move as far };
		static constexpr uint32_t expected[9] = { 0x10, 0x20, 0x40, 0x80, 0x08, 0x04, 0x02, 0x400, 0x200 };
		bool ok = true;
		for(uint16_t key = 1; key <= 9; key++) {
			State state = press({ key });
			ok &= state.Buttons == expected[key - 1] && isNear(state.X, 0) && isNear(state.Y, 0);
		}
		ok &= press({ 10 }).Left == 255 && press({ 11 }).Right == 255 && press({ 11 }).Left == 0;
		ok &= isNear(press({ 12 }).Y, -127) && isNear(press({ 13 }).Y, 127) && isNear(press({ 14 }).X, -127) && isNear(press({ 15 }).X, 127);
		ok &= isNear(press({ 12, 13 }).Y, 0) && isNear(press({ 14, 12 }).X, -90) && isNear(press({ 14, 12 }).Y, -90);
		Check("keyboard", ok);

		//Analog stick of a gamepad: XInput (up is positive), then DirectInput (up is negative), with a small dead zone
		ok = true;
		for(uint16_t axis : { 106, 114 }) {
			int direction = axis == 106 ? 1 : -1;
			auto isAt = [&](int x, int y, int expectedX, int expectedY) {
				_keys.Axes = { { (uint16_t)axis, (int16_t)x }, { (uint16_t)(axis + 1), (int16_t)(-y * direction) } };
				State state = press({});
				bool isOk = isNear(state.X, expectedX) && isNear(state.Y, expectedY);
				if(!isOk) {
					std::cout << "  axis " << axis << ", " << x << "," << y << ": " << state.X << "," << state.Y << "\n";
				}
				return isOk;
			};
			ok &= isAt(-32767, 0, -127, 0) && isAt(32767, 0, 127, 0) && isAt(0, -32767, 0, -127) && isAt(0, 32767, 0, 127) && isAt(16384, -16384, 55, -55);
			ok &= isAt(2000, -2000, 0, 0);
		}
		_keys.Axes = { { 108, 128 }, { 109, 255 } };
		State state = press({});
		ok &= state.Left == 128 && state.Right == 255;
		_keys.Axes.clear();
		Check("gamepad: analog stick and triggers", ok);

		//Turbo: pressed and released, again and again
		std::set<bool> states;
		_keys.PressedKeys = { 16 };
		for(int i = 0; i < 20; i++) {
			test.Run(1);
			states.insert((GetPort(test, 0, 1) & 0x04) != 0);
		}
		ok = states.size() == 2;
		_keys.PressedKeys.clear();
		Check("turbo", ok);

		//The arcade stick only has buttons: both groups of keys move it
		test.GetConfig().Port1.Type = ControllerType::DreamcastArcadeStick;
		test.Run(5);
		ok = press({ 12 }).Buttons == 0x10 && press({ 1 }).Buttons == 0x10 && press({ 15 }).Buttons == 0x80 && press({ 10 }).Buttons == 0x100 && press({ 11 }).Buttons == 0x01;
		_keys.PressedKeys.clear();
		Check("arcade stick", ok);
	}

	void CheckMovieText()
	{
		//Movies keep the state of the controllers as text
		TestConsole test;
		DreamcastController controller(&test.Emu, ControllerType::DreamcastController, 0, {});
		controller.SetBit(DreamcastController::A);
		controller.SetBit(DreamcastController::Left);
		controller.SetAnalogValue(DreamcastController::StickX, -100);
		controller.SetAnalogValue(DreamcastController::StickY, 27);
		controller.SetAnalogValue(DreamcastController::TriggerL, 255);
		controller.SetAnalogValue(DreamcastController::TriggerR, 3);
		string text = controller.GetTextState();
		DreamcastController copy(&test.Emu, ControllerType::DreamcastController, 0, {});
		copy.SetTextState(text);
		bool ok = copy.GetTextState() == text && copy.IsPressed(DreamcastController::A) && copy.IsPressed(DreamcastController::Left) && !copy.IsPressed(DreamcastController::B);
		ok &= copy.GetAnalogValue(DreamcastController::StickX) == -100 && copy.GetAnalogValue(DreamcastController::StickY) == 27;
		ok &= copy.GetAnalogValue(DreamcastController::TriggerL) == 255 && copy.GetAnalogValue(DreamcastController::TriggerR) == 3;
		Check("movies: controller as text (" + text + ")", ok);
	}

	void CheckMouse()
	{
		TestConsole test;
		test.GetConfig().Port1.Type = ControllerType::DreamcastMouse;
		if(!Load(test, "input.elf")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(20);
		bool ok = GetPort(test, 0, 0) == 0x00020000;

		auto move = [&](int16_t dx, int16_t dy) {
			input.Movement = { dx, dy };
			int x = 0;
			int y = 0;
			for(int i = 0; i < 6; i++) {
				test.Run(1);
				input.Movement = {};
				x += (int)(GetPort(test, 0, 2) & 0xFFFF) - 0x200;
				y += (int)(GetPort(test, 0, 2) >> 16) - 0x200;
			}
			return x == dx && y == dy;
		};
		ok &= move(10, 0) && move(0, 20) && move(-100, -50) && move(200, 100) && move(0, 0);

		//0: pressed
		static constexpr std::pair<int, uint32_t> buttons[] = { { DreamcastMouse::Left, 0x04 }, { DreamcastMouse::Right, 0x02 }, { DreamcastMouse::Middle, 0x08 } };
		for(auto [button, bit] : buttons) {
			input.Buttons[0] = 1 << button;
			test.Run();
			ok &= (~GetPort(test, 0, 1) & 0xFF) == bit;
		}
		Check("mouse", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	void CheckLightGun()
	{
		TestConsole test;
		test.GetConfig().Port1.Type = ControllerType::DreamcastLightGun;
		if(!Load(test, "input.elf")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		input.Position = { 320, 240 };
		test.Run(20);
		bool ok = GetPort(test, 0, 0) == 0x81000000;

		int firstX = 0;
		int firstY = 0;
		for(int y : { 10, 100, 230 }) {
			for(int x : { 10, 200, 320, 630 }) {
				input.Position = { (int16_t)x, (int16_t)y };
				test.Run(6);
				uint32_t position = GetPort(test, 0, 12);
				int posX = position & 0x3FF;
				int posY = position >> 16 & 0x3FF;
				if(firstX == 0) {
					firstX = posX - x;
					firstY = posY - y;
				}
				if(std::abs(posX - x - firstX) > 1 || std::abs(posY - y - firstY) > 1) {
					std::cout << "  gun at " << x << "," << y << ": " << posX << "," << posY << "\n";
					ok = false;
				}
			}
		}

		static constexpr std::pair<int, uint32_t> buttons[] = { { DreamcastLightGun::Trigger, 0x04 }, { DreamcastLightGun::Reload, 0x04 }, { DreamcastLightGun::B, 0x02 }, { DreamcastLightGun::Start, 0x08 }, { DreamcastLightGun::Up, 0x10 }, { DreamcastLightGun::Right, 0x80 } };
		for(auto [button, bit] : buttons) {
			input.Buttons[0] = 1 << button;
			test.Run(4);
			ok &= (~GetPort(test, 0, 1) & 0xFFFE) == bit;
		}

		//Outside of the picture: the gun doesn't see the beam, the last position stays
		input.Buttons[0] = 0;
		input.Position = { 100, 100 };
		test.Run(6);
		uint32_t position = GetPort(test, 0, 12);
		input.Position = { 500, 400 };
		input.Buttons[0] = 1 << DreamcastLightGun::Reload;
		test.Run(6);
		ok &= std::abs((int)(GetPort(test, 0, 12) & 0x3FF) - (int)(position & 0x3FF)) <= 1;
		input.Buttons[0] = 0;
		input.Position = { -1, -1 };
		test.Run(6);
		ok &= std::abs((int)(GetPort(test, 0, 12) & 0x3FF) - (int)(position & 0x3FF)) <= 1;
		Check("light gun", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	//Files of saved data in the test's folder
	static fs::path GetSaveFile(string name) { return fs::path(FolderUtilities::GetSaveFolder()) / name; }

	static uint32_t GetBlockSum(uint32_t port, uint32_t number)
	{
		//Same calculation as the program's
		uint32_t sum = 0;
		for(uint32_t i = 0; i < 128; i++) {
			sum = (sum << 1 | sum >> 31) + ((0x01010101 * i) ^ port ^ number);
		}
		return sum;
	}

	void CheckMemoryCards()
	{
		fs::remove_all(FolderUtilities::GetSaveFolder());
		bool ok = true;
		{
			TestConsole test;
			test.GetConfig().Port2.Type = ControllerType::DreamcastController;
			if(!Load(test, "input.elf")) {
				return;
			}
			TestInput input;
			test.Emu.RegisterInputProvider(&input);
			test.Run(130);
			//A formatted card with a screen and a clock, and the vibration pack. Nothing was saved: no files.
			ok &= GetPort(test, 0, 3) == 0x0E000000 && GetPort(test, 0, 4) == 0x00010000 && GetPort(test, 0, 5) == 0x55555555;
			ok &= !fs::exists(GetSaveFile("input.A1.vmu")) && !fs::exists(GetSaveFile("input.B1.vmu")) && !fs::exists(GetSaveFile("input.dcflash"));
			Check("memory cards: new card, no files for games that don't save", ok);

			//Both controllers save, then only the first one again
			input.Buttons[0] = input.Buttons[1] = 1 << DreamcastController::B;
			test.Run();
			input.Buttons[0] = input.Buttons[1] = 0;
			test.Run();
			ok = GetPort(test, 0, 6) == 7 && GetPort(test, 1, 6) == 7 && GetPort(test, 0, 7) == GetBlockSum(0, 0) && GetPort(test, 1, 7) == GetBlockSum(1, 1);
			test.Run(70);
			ok &= fs::exists(GetSaveFile("input.A1.vmu")) && fs::exists(GetSaveFile("input.B1.vmu")) && !fs::exists(GetSaveFile("input.C1.vmu"));
			input.Buttons[0] = 1 << DreamcastController::B;
			test.Run();
			test.Emu.UnregisterInputProvider(&input);
		}
		{
			TestConsole test;
			test.GetConfig().Port2.Type = ControllerType::DreamcastController;
			if(!Load(test, "input.elf")) {
				return;
			}
			test.Run(10);
			ok &= GetPort(test, 0, 7) == GetBlockSum(0, 2) && GetPort(test, 1, 7) == GetBlockSum(1, 1);

			//Reset, and power cycle
			test.Emu.Reset();
			test.Run(10);
			ok &= GetPort(test, 0, 7) == GetBlockSum(0, 2) && GetPort(test, 1, 7) == GetBlockSum(1, 1);

			//The cards stay when other devices are connected
			test.GetConfig().Port3.Type = ControllerType::DreamcastController;
			test.GetConfig().Vibration = false;
			test.Run(10);
			ok &= GetPort(test, 0, 7) == GetBlockSum(0, 2) && GetPort(test, 1, 7) == GetBlockSum(1, 1) && GetPort(test, 0, 4) == 0 && GetPort(test, 2, 0) != 0;
			test.GetConfig().Port2.Type = ControllerType::None;
			test.Run(10);
			test.GetConfig().Port2.Type = ControllerType::DreamcastController;
			test.Run(10);
			ok &= GetPort(test, 1, 7) == GetBlockSum(1, 1);
		}
		vector<char> card = ReadFile(GetSaveFile("input.A1.vmu"));
		//The same file as other emulators: 128 KB, the root block is the last one
		ok &= card.size() == 0x20000 && card.size() > 0x1FE00 && (uint8_t)card[0x1FE00] == 0x55;
		Check("memory cards: saved data", ok);
	}

	void CheckClock()
	{
		TestConsole test;
		if(!Load(test, "input.elf")) {
			return;
		}
		//Seconds since 1950. Tests always start on the 1st of January 2020
		constexpr uint32_t start = 1577836800u + (20 * 365 + 5) * 86400;
		test.Run(10);
		uint32_t first = test.GetResult(2);
		uint32_t date = GetPort(test, 0, 8);
		test.Run(300);
		uint32_t second = test.GetResult(2);
		bool ok = first == start && second - first >= 4 && second - first <= 6;
		//Memory card: year, month, day, hour, minute, second
		ok &= (date & 0xFFFF) == 2020 && (date >> 16) == 0x0101;
		if(!ok) {
			std::cout << "  " << first << " (expected " << start << "), " << (second - first) << " seconds, date " << HexUtilities::ToHex32(date) << "\n";
		}
		Check("clock of the console and of the memory card", ok);
	}

	void CheckVibration()
	{
		TestConsole test;
		if(!Load(test, "input.elf")) {
			return;
		}
		TestInput input;
		test.Emu.RegisterInputProvider(&input);
		test.Run(20);
		_keys.Forces.clear();
		input.Buttons[0] = 1 << DreamcastController::A;
		test.Run();
		input.Buttons[0] = 0;
		bool ok = GetPort(test, 0, 11) == 7 && !_keys.Forces.empty() && _keys.Forces[0] > 0;
		test.Run(300);
		ok &= !_keys.Forces.empty() && _keys.Forces.back() == 0;
		Check("vibration", ok);
		test.Emu.UnregisterInputProvider(&input);
	}

	static bool SetCheats(TestConsole& test, vector<string> lines)
	{
		vector<CheatCode> codes;
		for(string line : lines) {
			line.erase(std::remove(line.begin(), line.end(), ' '), line.end());
			CheatCode code = {};
			code.Type = CheatType::DreamcastCode;
			memcpy(code.Code, line.c_str(), std::min(line.size(), sizeof(code.Code) - 1));
			InternalCheatCode converted = {};
			if(!test.Emu.GetCheatManager()->GetConvertedCheat(code, converted)) {
				return false;
			}
			codes.push_back(code);
		}
		test.Emu.GetCheatManager()->SetCheats(codes);
		test.Console->ProcessNotification(ConsoleNotificationType::CheatsChanged, nullptr);
		return true;
	}

	void CheckCheats()
	{
		TestConsole test;
		if(!Load(test, "memory.elf")) {
			return;
		}
		test.Run(20);

		//The program copies what it reads at 8C300000 and AC300020 to results 8 and 9, then adds 1
		bool ok = test.GetResult(8) > 0x01020300 && test.GetResult(8) < 0x01020400;
		ok &= SetCheats(test, { "02300000 12345678", "01300020 0000ABCD", "00300023 000000EF", "8C400000 00001234", "8C400004 000000AB", "8C400008 89ABCDEF" });
		test.Run();
		ok &= test.GetResult(8) == 0x12345678 && test.GetResult(9) == 0xEF02ABCD;
		ok &= test.Read32(MemoryType::DreamcastWorkRam, 0x400000) == 0x1234 && test.Read8(MemoryType::DreamcastWorkRam, 0x400004) == 0xAB && test.Read32(MemoryType::DreamcastWorkRam, 0x400008) == 0x89ABCDEF;

		//Conditions: the next code is only used when the memory has this value
		ok &= SetCheats(test, { "0D400000 00001234", "00400010 00000001", "0D400000 00001235", "00400011 00000002", "0D400000 00011235", "00400012 00000003", "0D400000 00021235", "00400013 00000004", "0D400000 00031235", "00400014 00000005", "00400015 00000006" });
		test.Run();
		ok &= test.Read32(MemoryType::DreamcastWorkRam, 0x400010) == 0x04030001 && test.Read32(MemoryType::DreamcastWorkRam, 0x400014) == 0x00000600;

		//Turned off
		ok &= SetCheats(test, {});
		uint32_t before = test.GetResult(8);
		test.Run(3);
		ok &= test.GetResult(8) == before + 3;

		//Not a code
		for(string line : { "02300000", "02300000 1234567", "0230000G 12345678", "02300000 123456789", "05300000 12345678", "" }) {
			ok &= !SetCheats(test, { line });
		}
		Check("cheats", ok);
	}

	//See GetFreezeId in UI/Interop/MemoryTypeExtensions.cs
	static uint32_t GetUiAddress(MemoryType type, uint32_t offset)
	{
		switch(type) {
			case MemoryType::DreamcastWorkRam: return 0xD0000000 | offset;
			case MemoryType::DreamcastVideoRam: return 0xD1000000 | offset;
			case MemoryType::DreamcastSoundRam: return 0xD2000000 | offset;
			default: return 0xD3000000 | offset;
		}
	}

	void CheckFrozenMemory()
	{
		struct Counter
		{
			const char* Name;
			MemoryType Type;
			uint32_t Offset;
			uint32_t Address; //For the SH-4
		};
		static constexpr Counter counters[] = {
			{ "work RAM, with the cache", MemoryType::DreamcastWorkRam, 0x300000, 0x0C300000 },
			{ "work RAM, without the cache", MemoryType::DreamcastWorkRam, 0x300020, 0x0C300020 },
			{ "video RAM, 64-bit addresses", MemoryType::DreamcastVideoRam, 0x500000, 0x04500000 },
			{ "video RAM, 32-bit addresses", MemoryType::DreamcastVideoRam, 0x700008, 0x05380004 },
			{ "sound RAM", MemoryType::DreamcastSoundRam, 0x101000, 0x00901000 },
			{ "work RAM, bytes", MemoryType::DreamcastWorkRam, 0x300040, 0x0C300040 },
		};

		TestConsole test;
		if(!Load(test, "memory.elf")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		IDebugger* cpu = debugger->GetCpuDebugger(CpuType::DreamcastSh4);
		test.Run(20);

		for(int index = 0; index < 6; index++) {
			const Counter& counter = counters[index];
			AddressInfo address = debugger->GetAbsoluteAddress({ (int32_t)counter.Address, MemoryType::DreamcastSh4Memory });
			bool ok = address.Type == counter.Type && address.Address == (int32_t)counter.Offset;
			auto read = [&]() { return test.Read32(counter.Type, counter.Offset); };
			uint32_t value = read();
			test.Run(3);
			ok &= read() != value;

			for(bool useCpuAddress : { false, true }) {
				uint32_t start = useCpuAddress ? counter.Address : GetUiAddress(counter.Type, counter.Offset);
				//All the bytes, then a new value from the memory viewer
				cpu->UpdateFrozenAddresses(start, start + 3, true);
				bool states[6] = {};
				cpu->GetFrozenState(GetUiAddress(counter.Type, counter.Offset - 1), GetUiAddress(counter.Type, counter.Offset + 4), states);
				ok &= !states[0] && states[1] && states[2] && states[3] && states[4] && !states[5];
				value = read();
				test.Run(3);
				ok &= read() == value && test.GetResult(8 + index) == value;
				memory->SetMemoryValue(counter.Type, counter.Offset, 0x99);
				memory->SetMemoryValue(MemoryType::DreamcastSh4Memory, counter.Address + 3, 0x77);
				test.Run(3);
				value = (value & 0x00FFFF00) | 0x77000099;
				ok &= read() == value && test.GetResult(8 + index) == value;

				//Only one byte: the others still change
				cpu->UpdateFrozenAddresses(start + 1, start + 3, false);
				test.Run(3);
				ok &= (read() & 0xFF) == 0x99;
				cpu->UpdateFrozenAddresses(start, start + 3, false);
				value = read();
				test.Run(3);
				ok &= read() != value;
				cpu->GetFrozenState(start, start, states);
				ok &= !states[0];
			}

			//A state has other values: they are frozen, then
			std::stringstream state;
			value = read();
			cpu->UpdateFrozenAddresses(GetUiAddress(counter.Type, counter.Offset), GetUiAddress(counter.Type, counter.Offset + 3), true);
			test.Emu.Serialize(state, false, 0);
			memory->SetMemoryValue(counter.Type, counter.Offset + 1, 0x55);
			test.Run(1);
			ok &= (read() >> 8 & 0xFF) == 0x55;
			test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
			test.Run(2);
			ok &= read() == value;
			cpu->UpdateFrozenAddresses(GetUiAddress(counter.Type, counter.Offset), GetUiAddress(counter.Type, counter.Offset + 3), false);
			Check(string("frozen memory: ") + counter.Name, ok);
		}

		//Nothing stays frozen when the debugger is closed
		cpu->UpdateFrozenAddresses(0xD0300000, 0xD0300003, true);
		test.Run();
		uint32_t before = test.Read32(MemoryType::DreamcastWorkRam, 0x300000);
		test.Run();
		bool ok = test.Read32(MemoryType::DreamcastWorkRam, 0x300000) == before;
		test.Emu.StopDebugger();
		test.Run();
		Check("frozen memory: released with the debugger", ok && test.Read32(MemoryType::DreamcastWorkRam, 0x300000) != before);
	}

	void CheckMemoryViewer()
	{
		TestConsole test;
		if(!Load(test, "memory.elf")) {
			return;
		}
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		test.Run(20);

		bool ok = memory->GetMemorySize(MemoryType::DreamcastWorkRam) == 0x1000000 && memory->GetMemorySize(MemoryType::DreamcastVideoRam) == 0x800000;
		ok &= memory->GetMemorySize(MemoryType::DreamcastSoundRam) == 0x200000 && memory->GetMemorySize(MemoryType::DreamcastBootRom) == 0x200000;
		ok &= memory->GetMemorySize(MemoryType::DreamcastFlash) == 0x20000 && memory->GetMemorySize(MemoryType::DreamcastSh4Memory) == 0x10000000;

		//The program, in the file and in the memory
		vector<char> program = ReadFile(_folder / "memory.elf");
		uint32_t fileOffset = *(uint32_t*)(program.data() + *(uint32_t*)(program.data() + 0x1C) + 4);
		for(uint32_t i = 0; i < 0x100; i++) {
			ok &= memory->GetMemoryValue(MemoryType::DreamcastWorkRam, 0x10000 + i) == (uint8_t)program[fileOffset + i];
			ok &= memory->GetMemoryValue(MemoryType::DreamcastSh4Memory, 0x0C010000 + i) == (uint8_t)program[fileOffset + i];
		}
		ok &= memory->GetMemoryValue32(MemoryType::DreamcastWorkRam, 0x300000) == test.Read32(MemoryType::DreamcastWorkRam, 0x300000);
		vector<uint8_t> values(0x1000000);
		memory->GetMemoryState(MemoryType::DreamcastWorkRam, values.data());
		ok &= *(uint32_t*)(values.data() + 0x300000) == test.Read32(MemoryType::DreamcastWorkRam, 0x300000);
		Check("memory viewer: values", ok);

		auto isSame = [&](uint32_t address, MemoryType cpuMemory, MemoryType type, int32_t offset, bool checkReverse) {
			AddressInfo result = debugger->GetAbsoluteAddress({ (int32_t)address, cpuMemory });
			bool isOk = result.Type == type && result.Address == offset;
			if(checkReverse) {
				AddressInfo reverse = debugger->GetRelativeAddress({ offset, type }, cpuMemory == MemoryType::DreamcastSh4Memory ? CpuType::DreamcastSh4 : CpuType::DreamcastArm7);
				isOk &= reverse.Type == cpuMemory && (uint32_t)reverse.Address == address;
			}
			return isOk;
		};
		ok = isSame(0x0C123456, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastWorkRam, 0x123456, true);
		ok &= isSame(0x0D123456, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastWorkRam, 0x123456, false);
		ok &= isSame(0x04123456, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastVideoRam, 0x123456, true);
		ok &= isSame(0x05000004, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastVideoRam, 8, false);
		ok &= isSame(0x05400001, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastVideoRam, 5, false);
		ok &= isSame(0x00812345, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastSoundRam, 0x12345, true);
		ok &= isSame(0x00012345, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastBootRom, 0x12345, true);
		ok &= isSame(0x00201234, MemoryType::DreamcastSh4Memory, MemoryType::DreamcastFlash, 0x1234, true);
		ok &= isSame(0x005F8000, MemoryType::DreamcastSh4Memory, MemoryType::None, -1, false);
		ok &= isSame(0x08000000, MemoryType::DreamcastSh4Memory, MemoryType::None, -1, false);
		ok &= isSame(0x00012345, MemoryType::DreamcastArm7Memory, MemoryType::DreamcastSoundRam, 0x12345, true);
		ok &= isSame(0x00800000, MemoryType::DreamcastArm7Memory, MemoryType::None, -1, false);
		Check("memory viewer: addresses", ok);

		//The program sees the changes
		uint8_t newValues[4] = { 0x44, 0x33, 0x22, 0x11 };
		memory->SetMemoryValues(MemoryType::DreamcastWorkRam, 0x300000, newValues, 4);
		memory->SetMemoryValue(MemoryType::DreamcastSh4Memory, 0x0C300021, 0xAA);
		uint32_t counter = test.Read32(MemoryType::DreamcastWorkRam, 0x300020);
		test.Run(1);
		ok = test.GetResult(8) == 0x11223344 && test.GetResult(9) == counter;
		Check("memory viewer: changes seen by the program", ok);

		//The program itself, while it runs: the engine must translate it again. "frame + 1" becomes "frame + 2".
		ok = false;
		for(uint32_t i = 0x10000; i < 0x10800 && !ok; i += 2) {
			uint32_t opcode = memory->GetMemoryValue16(MemoryType::DreamcastWorkRam, i);
			if((opcode & 0xF0FF) == 0x7001) {
				memory->SetMemoryValue(MemoryType::DreamcastWorkRam, i, 0x02);
				test.Run(2);
				uint32_t frame = test.GetResult(0);
				test.Run(4);
				ok = test.GetResult(0) - frame > 4;
				memory->SetMemoryValue(MemoryType::DreamcastWorkRam, i, 0x01);
				test.Run(2);
				frame = test.GetResult(0);
				test.Run(4);
				ok &= test.GetResult(0) - frame == 4;
			}
		}
		Check("memory viewer: changes to the program", ok);
		test.Emu.StopDebugger();

		//Changes to the picture and to the textures can be seen
		TestConsole picture;
		if(!Load(picture, "polygons.elf")) {
			return;
		}
		debugger = picture.InitDebugger();
		picture.Run(20);
		uint8_t red[0x800];
		for(uint32_t i = 0; i < sizeof(red); i += 2) {
			red[i] = 0x00;
			red[i + 1] = 0xF8;
		}
		vector<uint8_t> before = GetSmallPicture(picture);
		debugger->GetMemoryDumper()->SetMemoryValues(MemoryType::DreamcastVideoRam, 0x600000, red, sizeof(red));
		picture.Run(4);
		vector<uint8_t> after = GetSmallPicture(picture);
		int changes = 0;
		for(size_t i = 0; i < before.size(); i++) {
			changes += std::abs(before[i] - after[i]) > 50 ? 1 : 0;
		}
		Check("memory viewer: changes to a texture", changes > 10);
		picture.Emu.StopDebugger();
	}

	void CheckFiles()
	{
		//The same disc in all the formats: 11 tests of the program (see test_disc in main.c), and the disc's music
		for(string name : { "game (Disc 1).gdi", "game.m3u", "redump.cue", "compressed.chd", "homebrew.cdi" }) {
			TestConsole test;
			if(!Load(test, name)) {
				continue;
			}
			bool ok = test.RunUntilResult(6, 1, 300);
			ok &= test.GetResult(1) == 11 && test.GetResult(2) == 0x7FF && test.Emu.GetRomInfo().Format == RomFormat::Dreamcast;
			ok &= test.GetResult(4) == (name == "homebrew.cdi" ? 0x20 : 0x80) && test.GetResult(5) == '1';
			test.Run(30);
			SoundRecorder sound;
			test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
			test.Run(60);
			test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
			ok &= std::abs(sound.GetFrequency(0) - 882) < 10 && std::abs(sound.GetFrequency(1) - 441) < 10 && sound.GetVolume(0) > 1000 && sound.GetVolume(1) > 1000;
			if(!ok) {
				std::cout << "  tests " << HexUtilities::ToHex32(test.GetResult(2)) << ", type " << test.GetResult(4) << ", music " << sound.GetFrequency(0) << " Hz (" << sound.GetVolume(0) << "), " << sound.GetFrequency(1) << " Hz (" << sound.GetVolume(1) << ")\n";
			}
			Check("file format: " + name, ok);
		}

		//Other discs and damaged files: no crash, and the discs of other consoles are left to these consoles
		bool ok = true;
		WriteFile(_home / "other.iso", vector<char>(2048 * 300, 0x20));
		for(string name : { "empty.chd", "empty.gdi", "empty.cdi", "empty.elf", "empty.cue" }) {
			WriteFile(_home / name, {});
		}
		WriteFile(_home / "text.cdi", vector<char>(3000, 'A'));
		WriteFile(_home / "text.gdi", vector<char>(300, 'A'));
		WriteFile(_home / "text.elf", vector<char>(300, 'A'));
		WriteFile(_home / "nothing.m3u", vector<char>(1, '\n'));
		{
			std::ofstream cue(_home / "other.cue");
			cue << "FILE \"other.iso\" BINARY\r\n  TRACK 01 MODE1/2048\r\n    INDEX 01 00:00:00\r\n";
			std::ofstream gdi(_home / "missing.gdi");
			gdi << "3\r\n1 0 4 2352 a.bin 0\r\n2 600 0 2352 b.raw 0\r\n3 45000 4 2352 c.bin 0\r\n";
			vector<char> chd = ReadFile(_folder / "compressed.chd");
			chd.resize(chd.size() / 2);
			WriteFile(_home / "half.chd", chd);
			vector<char> cdi = ReadFile(_folder / "homebrew.cdi");
			std::fill(cdi.end() - 300, cdi.end() - 8, 0x7F);
			WriteFile(_home / "damaged.cdi", cdi);
		}
		for(string name : { "other.cue", "empty.cue", "empty.chd", "empty.gdi", "empty.cdi", "empty.elf", "text.cdi", "text.gdi", "text.elf", "nothing.m3u", "missing.gdi", "half.chd", "damaged.cdi" }) {
			TestConsole test;
			if(test.Load(_home / name)) {
				std::cout << "  " << name << " was opened\n";
				ok = false;
			}
		}
		TestConsole test;
		ok &= Load(test, "game.m3u") && test.RunUntilResult(2, 0x7FF, 300);
		Check("other files", ok);
	}

	void CheckSound()
	{
		TestConsole test;
		if(!Load(test, "sound.elf")) {
			return;
		}
		test.Run(30);
		SoundRecorder sound;
		test.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
		test.Run(60);
		test.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
		//Left: started by the SH-4. Right: started by the program of the sound processor, which also counts
		bool ok = std::abs(sound.GetFrequency(0) - 441) < 5 && std::abs(sound.GetFrequency(1) - 882) < 5 && test.GetResult(1) > 1000;
		double seconds = 60 / test.Console->GetFps();
		ok &= std::abs(sound.Samples.size() / 2.0 - seconds * 44100) < 100;
		if(!ok) {
			std::cout << "  " << sound.GetFrequency(0) << " Hz, " << sound.GetFrequency(1) << " Hz, " << (sound.Samples.size() / 2) << " samples, counter " << test.GetResult(1) << "\n";
		}
		Check("sound: both processors", ok);
	}

	void CheckDiscs()
	{
		//A game with 2 discs
		TestConsole test;
		if(!Load(test, "game (Disc 1).gdi")) {
			return;
		}
		vector<string> list = test.Console->GetDiscList();
		bool ok = list.size() == 2 && fs::path(list[0]).filename() == "game (Disc 1).gdi" && fs::path(list[1]).filename() == "game (Disc 2).gdi";
		ok &= test.RunUntilResult(6, 1, 300) && test.GetResult(5) == '1' && fs::path(test.Console->GetCurrentDisc()).filename() == "game (Disc 1).gdi";

		//The drive is opened, then closed with the other disc in it
		test.Console->ChangeDisc(list[1]);
		ok &= fs::path(test.Console->GetCurrentDisc()).filename() == "game (Disc 2).gdi";
		ok &= test.RunUntilResult(3, 6, 60);
		ok &= test.RunUntilResult(6, 2, 400) && test.GetResult(2) == 0x7FF && test.GetResult(5) == '2';
		ok &= fs::path(test.Console->GetCurrentDisc()).filename() == "game (Disc 2).gdi";

		//A disc that doesn't exist: the drive stays open, then the first disc again
		test.Console->ChangeDisc((_home / "nothing.gdi").string());
		test.Run(200);
		ok &= test.GetResult(3) == 6;
		test.Console->ChangeDisc(list[0]);
		ok &= test.RunUntilResult(6, 3, 600) && test.GetResult(5) == '1';
		Check("game with 2 discs", ok);

		//A state contains the disc that was in the drive
		std::stringstream state;
		test.Emu.Serialize(state, false, 0);
		test.Console->ChangeDisc(list[1]);
		ok = test.RunUntilResult(6, 4, 600);
		test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
		test.Run(1);
		ok &= fs::path(test.Console->GetCurrentDisc()).filename() == "game (Disc 1).gdi" && test.GetResult(5) == '1';
		Check("disc in the save states", ok);

		//The saved data has the name of the first disc, for all of them
		fs::remove_all(FolderUtilities::GetSaveFolder());
		TestConsole second;
		ok = Load(second, "game (Disc 2).gdi") && second.Console->_saveName == "game (Disc 1)";
		TestConsole third;
		ok &= Load(third, "game (Disc 1).gdi") && third.Console->_saveName.empty();
		Check("names of the saved data", ok);
	}

	static ProgramResult GetState(TestConsole& test, SoundRecorder& sound)
	{
		ProgramResult result;
		vector<uint32_t> ram;
		for(MemoryType type : { MemoryType::DreamcastWorkRam, MemoryType::DreamcastSoundRam, MemoryType::DreamcastVideoRam }) {
			ConsoleMemoryInfo memory = test.Emu.GetMemory(type);
			ram.push_back(CRC32::GetCRC((uint8_t*)memory.Memory, memory.Size));
		}
		result.Ram = GetChecksum(ram);
		result.Sound = GetChecksum(sound.Samples);
		result.Picture = GetSmallPicture(test);
		return result;
	}

	void CheckSaveStates()
	{
		for(string name : { "polygons.elf", "picture.elf", "input.elf", "sound.elf", "memory.elf", "game (Disc 1).gdi", "homebrew.cdi" }) {
			TestConsole test;
			if(!Load(test, name)) {
				return;
			}
			test.Run(100);
			std::stringstream state;
			test.Emu.Serialize(state, false, 0);

			//The same frames again: after the state was saved, after it was loaded, and in a new console
			auto run = [](TestConsole& console) {
				SoundRecorder sound;
				console.Emu.GetSoundMixer()->RegisterAudioProvider(&sound);
				console.Run(60);
				console.Emu.GetSoundMixer()->UnregisterAudioProvider(&sound);
				return GetState(console, sound);
			};
			ProgramResult expected = run(test);
			string differences;
			state.seekg(0);
			test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
			string text = run(test).GetDifferences(expected);
			differences += text.empty() ? "" : " same console:" + text;
			{
				TestConsole other;
				if(!Load(other, name)) {
					return;
				}
				state.clear();
				state.seekg(0);
				other.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
				text = run(other).GetDifferences(expected);
				differences += text.empty() ? "" : " new console:" + text;
			}

			//The first console was replaced in the engine: it must continue where it was
			ProgramResult first = run(test);
			state.clear();
			state.seekg(0);
			test.Emu.Deserialize(state, SaveStateManager::FileFormatVersion, false);
			run(test);
			text = run(test).GetDifferences(first);
			differences += text.empty() ? "" : " replaced console:" + text;
			if(!differences.empty()) {
				std::cout << "  " << name << ":" << differences << "\n";
			}
			Check("save states: " + name, differences.empty());
		}

		//Damaged states: an error, and the console still works
		TestConsole test;
		if(!Load(test, "memory.elf")) {
			return;
		}
		test.Run(10);
		vector<uint8_t> data;
		bool ok = test.Console->GetCore()->SaveState(data) && data.size() > 0x1000000;
		for(size_t size : { (size_t)0, (size_t)3, (size_t)20, data.size() / 2, data.size() - 1 }) {
			ok &= !test.Console->GetCore()->LoadState(data.data(), (uint32_t)size);
		}
		ok &= test.Console->GetCore()->LoadState(data.data(), (uint32_t)data.size());
		uint32_t frame = test.GetResult(0);
		test.Run(5);
		ok &= test.GetResult(0) == frame + 5;
		Check("damaged save states", ok);
	}

	void CheckReset()
	{
		TestConsole test;
		if(!Load(test, "memory.elf")) {
			return;
		}
		test.Run(30);
		bool ok = test.GetResult(0) > 20;
		test.Emu.Reset();
		test.Run(5);
		ok &= test.GetResult(0) > 0 && test.GetResult(0) < 10;
		Check("reset", ok);
	}

	void CheckVideoSettings()
	{
		TestConsole test;
		if(!Load(test, "polygons.elf")) {
			return;
		}
		test.Run(20);
		vector<uint8_t> expected = GetSmallPicture(test);
		bool ok = true;
		struct Setting
		{
			const char* Name;
			std::function<void(DreamcastConfig&)> Apply;
			uint32_t Width;
			uint32_t Height;
		};
		DreamcastConfig& cfg = test.GetConfig();
		const Setting settings[] = {
			{ "1280x960", [](DreamcastConfig& c) { c.Resolution = DreamcastConfigResolution::X2; }, 1280, 960 },
			{ "2560x1920", [](DreamcastConfig& c) { c.Resolution = DreamcastConfigResolution::X4; }, 2560, 1920 },
			{ "widescreen", [](DreamcastConfig& c) { c.Widescreen = true; }, 853, 480 },
			{ "complete emulation of the picture memory", [](DreamcastConfig& c) { c.AccuratePicture = true; }, 640, 480 },
			{ "smooth textures", [](DreamcastConfig& c) { c.TextureFiltering = DreamcastConfigTextureFilter::Linear; c.AnisotropicFiltering = DreamcastConfigAnisotropicFilter::X16; }, 640, 480 },
			{ "memory card screen", [](DreamcastConfig& c) { c.ShowMemoryCardScreen = true; }, 640, 480 },
			{ "accurate transparency", [](DreamcastConfig& c) { c.AccurateTransparency = true; }, 640, 480 },
			{ "none", [](DreamcastConfig& c) {}, 640, 480 },
		};
		DreamcastConfig original = cfg;
		for(const Setting& setting : settings) {
			cfg = original;
			setting.Apply(cfg);
			test.Run(4);
			const DreamcastFrame& frame = test.Console->_frame;
			ProgramResult result;
			result.Picture = GetSmallPicture(test);
			ProgramResult reference;
			reference.Picture = expected;
			//The square and the ring have moved a bit: only the parts that don't move are compared
			int differences = 0;
			for(size_t i = 0; i < expected.size(); i++) {
				differences += std::abs(result.Picture[i] - expected[i]) > 40 ? 1 : 0;
			}
			bool isOk = std::abs(frame.Width - (int)setting.Width) <= 1 && frame.Height == (int)setting.Height && (cfg.Widescreen || differences < 40);
			//The picture for the save states always has the console's own size
			isOk &= test.Console->GetPpuFrame().Height == 480 && test.Console->GetPpuFrame().Width <= 854;
			if(!isOk) {
				std::cout << "  " << setting.Name << ": " << frame.Width << "x" << frame.Height << ", " << differences << " differences\n";
			}
			ok &= isOk;
		}
		Check("video settings", ok);

		//Region and cable
		ok = true;
		struct Mode
		{
			DreamcastConfigRegion Region;
			DreamcastConfigTvStandard TvStandard;
			DreamcastConfigCable Cable;
		};
		for(Mode mode : { Mode { DreamcastConfigRegion::Europe, DreamcastConfigTvStandard::Auto, DreamcastConfigCable::Rgb }, Mode { DreamcastConfigRegion::Japan, DreamcastConfigTvStandard::Ntsc, DreamcastConfigCable::Vga } }) {
			TestConsole other;
			other.GetConfig().Region = mode.Region;
			other.GetConfig().TvStandard = mode.TvStandard;
			other.GetConfig().Cable = mode.Cable;
			if(!Load(other, "polygons.elf")) {
				return;
			}
			other.Run(20);
			double fps = other.Console->GetFps();
			ok &= fps > 59 && fps < 61 && GetSmallPicture(other).size() == expected.size() && other.GetResult(0) > 5;
		}
		Check("regions and cables", ok);
	}

	template<typename T>
	static bool WaitFor(T condition, int seconds = 20)
	{
		for(int i = 0; i < seconds * 200; i++) {
			if(condition()) {
				return true;
			}
			std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(5));
		}
		return false;
	}

	void CheckRunningGame()
	{
		TestConsole test;
		test.Emu._isRunAheadFrame = false;
		if(!Load(test, "memory.elf", true)) {
			return;
		}

		auto isRunning = [&]() {
			uint32_t frame = test.Emu.GetFrameCount();
			return WaitFor([&]() { return test.Emu.GetFrameCount() > frame + 5; });
		};
		bool ok = isRunning();

		//The memory viewer's windows, while the game runs
		Debugger* debugger = test.InitDebugger();
		MemoryDumper* memory = debugger->GetMemoryDumper();
		ok &= isRunning();
		for(int i = 0; i < 30; i++) {
			debugger->GetCpuDebugger(CpuType::DreamcastSh4)->UpdateFrozenAddresses(0xD0300000, 0xD0300000, true);
			memory->SetMemoryValue(MemoryType::DreamcastWorkRam, 0x300000, i);
			ok &= isRunning() && memory->GetMemoryValue(MemoryType::DreamcastWorkRam, 0x300000) == i;
			debugger->GetCpuDebugger(CpuType::DreamcastSh4)->UpdateFrozenAddresses(0xD0300000, 0xD0300000, false);
		}
		Check("running game: memory viewer", ok);

		//Pause, one frame, and go on
		ok = true;
		test.Emu.Pause();
		ok &= WaitFor([&]() { return debugger->IsPaused(); });
		uint32_t frame = test.Emu.GetFrameCount();
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(100));
		ok &= test.Emu.GetFrameCount() == frame;
		debugger->Step(CpuType::DreamcastSh4, 1, StepType::PpuFrame);
		ok &= WaitFor([&]() { return test.Emu.GetFrameCount() == frame + 1; });
		std::this_thread::sleep_for(std::chrono::duration<int, std::milli>(100));
		ok &= test.Emu.GetFrameCount() == frame + 1;
		test.Emu.Resume();
		ok &= isRunning();
		Check("running game: pause", ok);

		//Save states
		string stateFile = (fs::path(FolderUtilities::GetHomeFolder()) / "test.mss").string();
		ok = test.Emu.GetSaveStateManager()->SaveState(stateFile);
		frame = test.Emu.GetFrameCount();
		ok &= isRunning() && isRunning() && isRunning();
		uint32_t later = test.Emu.GetFrameCount();
		ok &= test.Emu.GetSaveStateManager()->LoadState(stateFile);
		ok &= later > frame + 10 && test.Emu.GetFrameCount() < frame + 10;
		ok &= isRunning();
		Check("running game: save states", ok);
		test.Emu.StopDebugger();
		ok = isRunning();
		Check("running game: debugger closed", ok);

		//Rewind
		test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 300;
		uint32_t startFrame = test.Emu.GetFrameCount();
		ok = WaitFor([&]() { return test.Emu.GetFrameCount() > startFrame + 300; }, 60);
		uint32_t lastFrame = test.Emu.GetFrameCount();
		test.Emu.GetRewindManager()->StartRewinding();
		ok &= WaitFor([&]() { return test.Emu.GetFrameCount() < lastFrame - 200; }, 60);
		test.Emu.GetRewindManager()->StopRewinding();
		ok &= WaitFor([&]() { return !test.Emu.GetRewindManager()->IsRewinding(); });
		ok &= test.Emu.GetFrameCount() < lastFrame - 50 && isRunning();
		test.Emu.GetSettings()->GetPreferences().RewindBufferSize = 0;
		Check("running game: rewind", ok);

		//Reset, power cycle, then another game
		ok = isRunning();
		frame = test.Emu.GetFrameCount();
		test.InitDebugger();
		test.Emu.ReloadRom(true);
		ok &= isRunning() && test.Emu.GetFrameCount() < frame;
		ok &= Load(test, "polygons.elf", true) && isRunning();
		test.Emu.StopDebugger();
		ok &= isRunning();

		//A second console while the first one runs, like the history viewer
		{
			TestConsole second;
			ok &= Load(second, "game (Disc 1).gdi");
			second.Run(20);
			ok &= second.GetResult(0) > 0;
			ok &= isRunning();
		}
		ok &= isRunning();
		test.Emu.Stop(false);
		Check("running game: power cycle, other game, second console", ok);
	}

public:
	FeatureChecks(fs::path folder, fs::path home) : _folder(folder), _home(home) {}

	int Run(const vector<string>& parts)
	{
		auto run = [&](const char* name, void (FeatureChecks::*check)()) {
			if(parts.empty() || std::find(parts.begin(), parts.end(), name) != parts.end()) {
				(this->*check)();
			}
		};

		KeyManager::RegisterKeyManager(&_keys);
		run("input", &FeatureChecks::CheckControllers);
		run("input", &FeatureChecks::CheckKeys);
		run("input", &FeatureChecks::CheckMovieText);
		run("input", &FeatureChecks::CheckMouse);
		run("input", &FeatureChecks::CheckLightGun);
		run("input", &FeatureChecks::CheckVibration);
		run("cards", &FeatureChecks::CheckMemoryCards);
		run("cards", &FeatureChecks::CheckClock);
		run("cheats", &FeatureChecks::CheckCheats);
		run("freeze", &FeatureChecks::CheckFrozenMemory);
		run("memory", &FeatureChecks::CheckMemoryViewer);
		run("files", &FeatureChecks::CheckFiles);
		run("files", &FeatureChecks::CheckSound);
		run("discs", &FeatureChecks::CheckDiscs);
		run("states", &FeatureChecks::CheckSaveStates);
		run("states", &FeatureChecks::CheckReset);
		run("video", &FeatureChecks::CheckVideoSettings);
		run("thread", &FeatureChecks::CheckRunningGame);
		KeyManager::RegisterKeyManager(nullptr);
		return _failures == 0 ? 0 : 1;
	}
};
