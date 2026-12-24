// singlestep.cpp - tests the shared NMOS 6502 engine (Core/Shared/Processors/M6502), used by the
// Atari consoles, against the SingleStepTests 65x02 "6502" suite
// (https://github.com/SingleStepTests/65x02).
//
// Each test gives the registers and memory before one instruction, and the registers, memory and
// every bus access (address, value, read or write) after it. The engine runs on a flat 64 KB RAM.
// Decimal mode and the undocumented instructions are part of the suite.
//
// Usage: m6502-singlestep [--details N] <file.json | directory> ...   (exit 1 on any mismatch)

#include "pch.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <thread>
#include <nlohmann/json.hpp>
#include "Shared/Processors/M6502/M6502Engine.h"
#include "Shared/Processors/M6502/M6502Engine.inl"

using json = nlohmann::json;
namespace fs = std::filesystem;

struct BusAccess
{
	uint16_t Addr;
	uint8_t Value;
	bool Write;
};

class TestCpu : public M6502Engine<TestCpu>
{
	friend class M6502Engine<TestCpu>;

private:
	template<MemoryOperationType type>
	uint8_t BusRead(uint16_t addr)
	{
		Trace.push_back({ addr, Ram[addr], false });
		return Ram[addr];
	}

	template<MemoryOperationType type>
	void BusWrite(uint16_t addr, uint8_t value)
	{
		Trace.push_back({ addr, value, true });
		Ram[addr] = value;
	}

	void OnInstruction() {}
	void OnInterrupt(uint16_t originalPc, uint16_t handlerPc, bool nmi) {}

public:
	uint8_t Ram[0x10000] = {};
	vector<BusAccess> Trace;
};

template class M6502Engine<TestCpu>;

static string RunTest(TestCpu& cpu, const json& test)
{
	const json& before = test["initial"];
	const json& after = test["final"];

	M6502State& s = cpu.GetState();
	s = {};
	s.PC = before["pc"];
	s.SP = before["s"];
	s.A = before["a"];
	s.X = before["x"];
	s.Y = before["y"];
	s.PS = before["p"];
	for(const json& byte : before["ram"]) {
		cpu.Ram[byte[0].get<uint16_t>()] = byte[1];
	}
	cpu.Trace.clear();
	cpu.Exec();

	const json& cycles = test["cycles"];
	//STP never ends: compare as many cycles as the test lists
	while(s.Stopped && cpu.Trace.size() < cycles.size()) {
		cpu.Exec();
	}

	std::ostringstream out;
	out << std::hex << std::uppercase;
	auto check = [&](const char* name, int actual, const char* key) {
		int expected = after[key];
		if(actual != expected) {
			out << " " << name << "=" << actual << " (expected " << expected << ")";
		}
	};
	if(!s.Stopped) {
		check("PC", s.PC, "pc");
	}
	check("SP", s.SP, "s");
	check("A", s.A, "a");
	check("X", s.X, "x");
	check("Y", s.Y, "y");
	check("PS", s.PS, "p");
	for(const json& byte : after["ram"]) {
		uint16_t addr = byte[0];
		if(cpu.Ram[addr] != byte[1].get<uint8_t>()) {
			out << " [" << addr << "]=" << (int)cpu.Ram[addr] << " (expected " << (int)byte[1].get<uint8_t>() << ")";
		}
	}

	bool sameTrace = cpu.Trace.size() == cycles.size();
	for(size_t i = 0; i < cycles.size() && sameTrace; i++) {
		sameTrace = cpu.Trace[i].Addr == cycles[i][0].get<uint16_t>() && cpu.Trace[i].Value == cycles[i][1].get<uint8_t>() && cpu.Trace[i].Write == (cycles[i][2] == "write");
	}
	if(!sameTrace) {
		out << " bus:";
		for(BusAccess& access : cpu.Trace) {
			out << " " << access.Addr << (access.Write ? "<" : ">") << (int)access.Value;
		}
		out << " (expected";
		for(const json& cycle : cycles) {
			out << " " << cycle[0].get<int>() << (cycle[2] == "write" ? "<" : ">") << cycle[1].get<int>();
		}
		out << ")";
	}

	//Leave the memory empty for the next test
	for(BusAccess& access : cpu.Trace) {
		cpu.Ram[access.Addr] = 0;
	}
	for(const json& byte : before["ram"]) {
		cpu.Ram[byte[0].get<uint16_t>()] = 0;
	}
	return out.str();
}

int main(int argc, char** argv)
{
	uint32_t details = 3;
	vector<fs::path> files;
	for(int i = 1; i < argc; i++) {
		string arg = argv[i];
		if(arg == "--details" && i + 1 < argc) {
			details = (uint32_t)std::stoul(argv[++i]);
		} else if(fs::is_directory(arg)) {
			for(const fs::directory_entry& entry : fs::directory_iterator(arg)) {
				if(entry.path().extension() == ".json") {
					files.push_back(entry.path());
				}
			}
		} else {
			files.push_back(arg);
		}
	}
	std::sort(files.begin(), files.end());

	std::atomic<size_t> next = 0;
	std::atomic<uint64_t> total = 0;
	std::atomic<uint64_t> failed = 0;
	std::mutex lock;
	auto worker = [&]() {
		std::unique_ptr<TestCpu> cpu(new TestCpu());
		for(size_t i = next++; i < files.size(); i = next++) {
			std::ifstream file(files[i]);
			json tests = json::parse(file);
			uint32_t count = 0;
			std::ostringstream log;
			for(const json& test : tests) {
				string error = RunTest(*cpu, test);
				if(!error.empty() && count++ < details) {
					log << "  " << test["name"].get<string>() << ":" << error << "\n";
				}
			}
			total += tests.size();
			failed += count;
			if(count) {
				auto guard = std::lock_guard<std::mutex>(lock);
				std::cout << "FAIL " << files[i].stem().string() << ": " << count << "/" << tests.size() << "\n"
							 << log.str();
			}
		}
	};

	vector<std::thread> threads;
	for(uint32_t i = 0; i < std::max(1u, std::thread::hardware_concurrency()); i++) {
		threads.emplace_back(worker);
	}
	for(std::thread& thread : threads) {
		thread.join();
	}

	std::cout << files.size() << " opcodes, " << (total - failed) << "/" << total << " tests passed\n";
	return failed || !total ? 1 : 0;
}
