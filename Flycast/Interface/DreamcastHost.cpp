#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <memory>
#include "DreamcastHost.h"
#include "types.h"
#include "audio/audiostream.h"
#include "hw/aica/aica_if.h"
#include "hw/mem/addrspace.h"
#include "hw/mem/mem_watch.h"
#include "hw/sh4/dyna/blockmanager.h"
#include "hw/sh4/dyna/ngen.h"
#include "hw/sh4/sh4_if.h"
#include "hw/sh4/sh4_sched.h"
#include "oslib/host_context.h"
#include "oslib/oslib.h"
#include "oslib/resources.h"
#include "oslib/storage.h"
#include "rend/TexCache.h"
#include "../../Utilities/miniz.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#endif

DreamcastHost EngineHost;

//---- Messages ----

static std::string FormatText(const char* format, va_list args)
{
	char text[1024];
	vsnprintf(text, sizeof(text), format, args);
	std::string result = text;
	while(!result.empty() && result.back() == '\n') {
		result.pop_back();
	}
	return result;
}

void GenericLog(LogTypes::LOG_LEVELS level, LogTypes::LOG_TYPE type, const char* file, int line, const char* fmt, ...)
{
	if(level != LogTypes::LERROR || !EngineHost.Callbacks) {
		return;
	}

	va_list args;
	va_start(args, fmt);
	std::string text = FormatText(fmt, args);
	va_end(args);

	//The files with the saved data are written by the rest of the emulator
	if(text.compare(0, 30, "Failed to create VMU save file") != 0 && text.compare(0, 24, "Cannot save flash/nvmem ") != 0) {
		EngineHost.Callbacks->ProcessLogMessage(false, text.c_str());
	}
}

void os_notify(const char* msg, int durationMs, const char* details)
{
	if(EngineHost.Callbacks) {
		EngineHost.Callbacks->ProcessLogMessage(true, msg);
	}
}

//The engine calls these two functions, one after the other, when it can't go on
static std::string fatalError;

void fatal_error(const char* text, ...)
{
	va_list args;
	va_start(args, text);
	fatalError = FormatText(text, args);
	va_end(args);
}

[[noreturn]] void os_DebugBreak()
{
	std::string error = fatalError.empty() ? "Unknown error" : fatalError;
	fatalError.clear();
	throw FlycastException(error);
}

//Only used on Linux by the engine's threads, which aren't used here
void os_SetThreadName(const char* name) {}

//---- Sound ----

void InitAudio() {}
void TermAudio() {}

void WriteSample(s16 right, s16 left)
{
	//More than one second: nobody takes the sound
	if(EngineHost.Audio.size() < DreamcastCore::AudioRate * 2) {
		EngineHost.Audio.push_back(left);
		EngineHost.Audio.push_back(right);
	}
}

//---- Files ----

static constexpr const char* FilePrefix = "mesen:";

static std::filesystem::path ToPath(const std::string& path)
{
	return std::filesystem::u8path(path);
}

static std::string ToString(const std::filesystem::path& path)
{
	auto text = path.u8string();
	return std::string(text.begin(), text.end());
}

class MemoryFile : public hostfs::File
{
private:
	std::vector<uint8_t> _data;
	size_t _position = 0;

public:
	MemoryFile(const std::vector<uint8_t>& data) : _data(data) {}

	size_t read(void* buffer, size_t size, size_t count) override
	{
		size_t available = size ? std::min(count, (_data.size() - _position) / size) : 0;
		memcpy(buffer, _data.data() + _position, available * size);
		_position += available * size;
		return available;
	}

	size_t write(const void* buffer, size_t size, size_t count) override { return 0; }
	s64 tell() override { return (s64)_position; }

	int seek(s64 offset, int whence) override
	{
		s64 position = offset + (whence == SEEK_CUR ? (s64)_position : (whence == SEEK_END ? (s64)_data.size() : 0));
		if(position < 0 || position > (s64)_data.size()) {
			return -1;
		}
		_position = (size_t)position;
		return 0;
	}

	char* gets(char* str, int count) override { return nullptr; }
	s64 size() override { return (s64)_data.size(); }
	int eof() override { return _position >= _data.size(); }
	int error() override { return 0; }
};

namespace hostfs
{
	AllStorage& storage()
	{
		static AllStorage instance;
		return instance;
	}

	std::vector<FileInfo> AllStorage::listContent(const std::string& path) { return {}; }
	std::string AllStorage::getDefaultDirectory() { return ""; }

	File* AllStorage::openFile(const std::string& path, const std::string& mode)
	{
		if(path.compare(0, strlen(FilePrefix), FilePrefix) == 0) {
			std::string name = path.substr(strlen(FilePrefix));
			const std::vector<uint8_t>* data = nullptr;
			if(name == "flash") {
				data = &EngineHost.Flash;
			} else if(name.size() == 2 && name[1] == '1' && name[0] >= 'A' && name[0] < 'A' + DreamcastHost::PortCount) {
				data = &EngineHost.MemoryCards[name[0] - 'A'];
			}
			return data && !data->empty() ? new MemoryFile(*data) : nullptr;
		}

		FILE* file = nowide::fopen(path.c_str(), mode.c_str());
		return file ? new StdFile(file) : nullptr;
	}

	std::string AllStorage::getParentPath(const std::string& path) { return ToString(ToPath(path).parent_path()); }

	std::string AllStorage::getSubPath(const std::string& reference, const std::string& subpath)
	{
		std::filesystem::path file = ToPath(subpath);
		return ToString(file.is_absolute() ? file : ToPath(reference) / file);
	}

	bool AllStorage::exists(const std::string& path)
	{
		std::error_code error;
		return std::filesystem::exists(ToPath(path), error);
	}

	FileInfo AllStorage::getFileInfo(const std::string& path)
	{
		std::error_code error;
		std::filesystem::path file = ToPath(path);
		FileInfo info;
		info.path = path;
		info.name = ToString(file.filename());
		info.isDirectory = std::filesystem::is_directory(file, error);
		if(!info.isDirectory) {
			info.size = (size_t)std::filesystem::file_size(file, error);
			if(error) {
				throw StorageException("File not found: " + path);
			}
		}
		return info;
	}

	//The saved data: read from EngineHost, never written by the engine
	std::string getVmuPath(const std::string& port, bool save) { return save ? "" : FilePrefix + port; }
	std::string getFlashSavePath(const std::string& prefix, const std::string& name) { return ""; }

	std::string findFlash(const std::string& prefix, const std::string& names)
	{
		return names.find("nvmem") != std::string::npos ? FilePrefix + std::string("flash") : EngineHost.BiosPath;
	}
}

//---- Characters of the built-in BIOS ----

static const char* const biosFont[] = {
#include "BiosFont.inc"
};

//"BiosFont.inc" (written by vendor.py) has the size of the data, then the data compressed with zlib: 4 bytes in 5 characters
static std::vector<uint8_t> DecodeFont()
{
	std::vector<uint8_t> packed;
	uint32_t value = 0;
	int count = 0;
	for(size_t i = 1; i < std::size(biosFont); i++) {
		for(const char* c = biosFont[i]; *c; c++) {
			//The characters are those from '(' to '|', but '}' and '~' take the place of '\\' and '?'
			value = value * 85 + ((*c == '}' ? '\\' : (*c == '~' ? '?' : *c)) - '(');
			if(++count == 5) {
				for(int shift = 24; shift >= 0; shift -= 8) {
					packed.push_back((uint8_t)(value >> shift));
				}
				value = 0;
				count = 0;
			}
		}
	}

	std::vector<uint8_t> font(strtoul(biosFont[0], nullptr, 10));
	mz_ulong size = (mz_ulong)font.size();
	if(mz_uncompress(font.data(), &size, packed.data(), (mz_ulong)packed.size()) != MZ_OK || size != font.size()) {
		font.clear();
	}
	return font;
}

std::unique_ptr<u8[]> resource::load(const std::string& path, size_t& size)
{
	size = 0;
	if(path != "fonts/biosfont.bin") {
		return nullptr;
	}

	static const std::vector<uint8_t> font = DecodeFont();
	size = font.size();
	std::unique_ptr<u8[]> data(new u8[size]);
	memcpy(data.get(), font.data(), size);
	return data;
}

//---- Time ----

//The time of the console's clock: always the same one when a movie or a state is played again
uint32_t DreamcastHost::GetClockSeconds()
{
	return EngineHost.Time + (uint32_t)(sh4_sched_now64() / SH4_MAIN_CLOCK);
}

//---- Memory protection: the engine sees writes to its programs and textures, and finds the fast way for each access to the memory ----

static bool HandleFault(void* address, host_context_t& context)
{
	u8* addr = (u8*)address;
	if(addrspace::virtmemEnabled() && (addr < (u8*)p_sh4rcb || addr >= addrspace::ram_base + 0x20000000 + ARAM_SIZE_MAX)) {
		//Not the engine's memory
		return false;
	}
	if(memwatch::writeAccess(addr) || bm_RamWriteAccess(addr) || VramLockedWrite(addr)) {
		return true;
	}
#if FEAT_SHREC == DYNAREC_JIT
	return addrspace::bm_lockedWrite(addr) || (addrspace::virtmemEnabled() && sh4Dynarec->rewrite(context, address));
#else
	return false;
#endif
}

#ifdef _WIN32

static LONG WINAPI ProcessException(EXCEPTION_POINTERS* info)
{
	if(info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || info->ExceptionRecord->NumberParameters < 2) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	host_context_t context = {};
#if defined(_M_AMD64)
	context.pc = info->ContextRecord->Rip;
	context.rsp = info->ContextRecord->Rsp;
	context.r9 = info->ContextRecord->R9;
	context.rcx = info->ContextRecord->Rcx;
#endif
	if(!HandleFault((void*)info->ExceptionRecord->ExceptionInformation[1], context)) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
#if defined(_M_AMD64)
	info->ContextRecord->Rip = context.pc;
	info->ContextRecord->Rsp = context.rsp;
	info->ContextRecord->R9 = context.r9;
	info->ContextRecord->Rcx = context.rcx;
#endif
	return EXCEPTION_CONTINUE_EXECUTION;
}

void DreamcastHost::InstallFaultHandler()
{
	AddVectoredExceptionHandler(1, ProcessException);
}

#else

void context_from_segfault(host_context_t* context, void* source);
void context_to_segfault(host_context_t* context, void* target);

static struct sigaction previousHandlers[2];

static void ProcessSignal(int number, siginfo_t* info, void* data)
{
	host_context_t context = {};
	context_from_segfault(&context, data);
	if(HandleFault(info->si_addr, context)) {
		context_to_segfault(&context, data);
		return;
	}

	//Not for the engine
	const struct sigaction& previous = previousHandlers[number == SIGBUS ? 1 : 0];
	if(previous.sa_flags & SA_SIGINFO) {
		previous.sa_sigaction(number, info, data);
	} else if(previous.sa_handler == SIG_DFL || previous.sa_handler == SIG_IGN) {
		//The same instruction runs again, without this function
		sigaction(number, &previous, nullptr);
	} else {
		previous.sa_handler(number);
	}
}

void DreamcastHost::InstallFaultHandler()
{
	struct sigaction action = {};
	action.sa_sigaction = ProcessSignal;
	action.sa_flags = SA_SIGINFO;
	sigemptyset(&action.sa_mask);
	sigaction(SIGSEGV, &action, &previousHandlers[0]);
	sigaction(SIGBUS, &action, &previousHandlers[1]);
}

#endif
