//The parts of Flycast that MesenCE doesn't use: arcade machines, network, translations, custom textures, achievements...
//The rest of the engine calls these functions, even when there is only a Dreamcast.
#include <filesystem>
#include <future>
#include <memory>
#include "types.h"
#include "serialize.h"
#include "achievements/achievements.h"
#include "audio/audiostream.h"
#include "cfg/option.h"
#include "hw/bba/bba.h"
#include "hw/maple/maple_devs.h"
#include "hw/naomi/atomiswave.h"
#include "hw/naomi/card_reader.h"
#include "hw/naomi/naomi.h"
#include "hw/naomi/naomi_cart.h"
#include "hw/naomi/systemsp.h"
#include "network/ggpo.h"
#include "network/net_handshake.h"
#include "network/netservice.h"
#include "oslib/directory.h"
#include "oslib/i18n.h"
#include "oslib/oslib.h"
#include "rend/CustomTexture.h"

struct Renderer;

//The options: DreamcastCore gives them their values
namespace config
{
	Option<bool> DynarecEnabled("", true);
	IntOption Sh4Clock("", 200);

	Option<int> Cable("", 0);
	Option<int> Region("", 1);
	Option<int> Broadcast("", 0);
	Option<int> Language("", 1);
	Option<bool> ForceFreePlay("", true);

	Option<bool> DSPEnabled("", true);
	Option<bool> VmuSound("", false);

	RendererOption RendererType;
	Option<bool> UseMipmaps("", true);
	Option<bool> Widescreen("");
	Option<bool> SuperWidescreen("");
	Option<bool> RenderToTextureBuffer("");
	Option<bool> TranslucentPolygonDepthMask("");
	Option<bool> ModifierVolumes("", true);
	IntOption TextureUpscale("", 1);
	IntOption MaxFilteredTextureSize("", 256);
	Option<float> ExtraDepthScale("", 1.f);
	Option<bool> CustomTextures("");
	Option<bool> PreloadCustomTextures("");
	Option<bool> DumpTextures("");
	Option<bool> DumpUniqueTextures("");
	Option<bool> DumpReplacedTextures("");
	Option<int> ScreenStretching("", 100);
	Option<bool> Fog("", true);
	Option<bool> FloatVMUs("");
	Option<bool> Rotate90("");
	Option<bool> PerStripSorting("");
	Option<bool> DelayFrameSwapping("", true);
	Option<bool> WidescreenGameHacks("");
	std::array<Option<int>, 4> CrosshairColor { Option<int>(""), Option<int>(""), Option<int>(""), Option<int>("") };
	Option<int> SkipFrame("");
	Option<int> MaxThreads("", 3);
	Option<int> AutoSkipFrame("");
	Option<int> RenderResolution("", 480);
	Option<bool> IntegerScale("");
	Option<bool> LinearInterpolation("", true);
	Option<bool> VSync("");
	Option<bool> ThreadedRendering("", false); //Everything runs in the emulator's thread
	Option<bool> VblankPacing("", true); //One frame of the console for each call
	Option<int> AnisotropicFiltering("", 1);
	Option<int> TextureFiltering("");
	Option<bool> PowerVR2Filter("");
	Option<int64_t> PixelBufferSize("", 512_MB);
	IntOption PerPixelLayers("", 32);
	Option<bool> NativeDepthInterpolation("");
	Option<bool> EmulateFramebuffer("");
	Option<bool> FixUpscaleBleedingEdge("", true);

	Option<bool> SerialConsole("");
	Option<bool> SerialPTY("");
	Option<bool> UseReios("");
	Option<bool> OpenGlChecks("");
	Option<bool> FastGDRomLoad("");
	Option<bool> RamMod32MB("");

	Option<bool> EmulateBBA("");
	Option<bool> GGPOEnable("");
	Option<int> GGPODelay("");
	Option<int> MultiboardSlaves("");
	Option<bool> BattleCableEnable("");
	Option<bool> UseDCNet("");
	OptionString ISPUsername("", "mesen");

	Option<int> VirtualGamepadVibration("");
	std::array<Option<MapleDeviceType>, 4> MapleMainDevices {
		Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None)
	};
	std::array<std::array<Option<MapleDeviceType>, 2>, 4> MapleExpansionDevices {
		Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None),
		Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None), Option<MapleDeviceType>("", MDT_None)
	};
	Option<bool> UsePhysicalVmuMemory("");
}

//Achievements
void achievements::serialize(Serializer& ser) {}
void achievements::deserialize(Deserializer& deser) {}

//Broadband adapter (network): not connected
void bba_Term() {}
void bba_Reset(bool hard) {}
u32 bba_ReadMem(u32 addr, u32 sz) { return 0; }
void bba_WriteMem(u32 addr, u32 data, u32 sz) {}
void bba_Serialize(Serializer& ser) {}
void bba_Deserialize(Deserializer& deser) {}

//The modem is there, like in the console, but nobody answers
namespace net::modbba
{
	bool start() { return false; }
	void stop() {}
	void writeModem(u8 b) {}
	int readModem() { return -1; }
	int modemAvailable() { return 0; }
}

//Games over the network
namespace ggpo
{
	bool inRollback = false;
	void getInput(MapleInputState inputState[4]) { memcpy(inputState, mapleInputState, sizeof(mapleInputState)); }
	bool nextFrame() { return true; }
	bool active() { return false; }
	void endOfFrame() {}
}
NetworkHandshake* NetworkHandshake::instance;
void NetworkHandshake::init() {}
void NetworkHandshake::term() {}
bool naomiNetworkSupported() { return false; }

//Arcade machines
u8* EEPROM;
bool bios_loaded;
Cartridge* CurrentCartridge;
InputDescriptors* NaomiGameInputs;
u8 mo_buttons[4] = { 0xFF, 0xFF, 0xFF, 0xFF };
s32 mo_x_abs[4];
s32 mo_y_abs[4];

std::shared_ptr<maple_device> MIE::Create() { return nullptr; }
std::shared_ptr<maple_device> RFIDReaderWriter::Create() { return nullptr; }
void insertRfidCard(int playerNum) {}
void card_reader::derbyInit() {}
void card_reader::insertCard(int playerNum) {}

u32 atomiswave::readMem_A0_006(u32 addr, u32 size) { return 0; }
void atomiswave::writeMem_A0_006(u32 addr, u32 data, u32 size) {}

namespace systemsp
{
	template<typename T> T readMemArea0(u32 addr) { return 0; }
	template u8 readMemArea0<>(u32 addr);
	template u16 readMemArea0<>(u32 addr);
	template u32 readMemArea0<>(u32 addr);

	template<typename T> void writeMemArea0(u32 addr, T value) {}
	template void writeMemArea0<>(u32 addr, u8 value);
	template void writeMemArea0<>(u32 addr, u16 value);
	template void writeMemArea0<>(u32 addr, u32 value);
}

void naomi_reg_Init() {}
void naomi_reg_Term() {}
void naomi_reg_Reset(bool hard) {}
void naomi_Serialize(Serializer& ser) {}
void naomi_Deserialize(Deserializer& deser) {}
u32 ReadMem_naomi(u32 addr, u32 size) { return 0; }
void WriteMem_naomi(u32 addr, u32 data, u32 size) {}
u16 NaomiBoardIDRead() { return 0; }
void NaomiBoardIDWrite(u16 data) {}
u32 g2ext_readMem(u32 addr, u32 size) { return 0; }
void g2ext_writeMem(u32 addr, u32 data, u32 size) {}

void naomi_cart_LoadRom(const std::string& path, const std::string& fileName, LoadProgress* progress) {}
int naomi_cart_GetPlatform(const char* path) { return DC_PLATFORM_DREAMCAST; }
void naomi_cart_LoadBios(const char* filename) {}
void naomi_cart_ConfigureEEPROM() {}
void naomi_cart_serialize(Serializer& ser) {}
void naomi_cart_deserialize(Deserializer& deser) {}

//Custom textures
CustomTexture custom_texture;
class WorkerThread {};
CustomTexture::~CustomTexture() {}
bool CustomTexture::init() { return false; }
bool CustomTexture::enabled() { return false; }
bool CustomTexture::preloaded() { return true; }
void CustomTexture::loadCustomTextureAsync(BaseTextureCacheData* texture_data) {}
void CustomTexture::dumpTexture(BaseTextureCacheData* texture, int w, int h, void* src_buffer) {}
void CustomTexture::terminate() {}

//Translations: only English
namespace i18n
{
	std::string Ts(const std::string& msg) { return msg; }
	const char* T(const char* msg) { return msg; }
	const char* translateCtx(const std::string& context, const char* msg) { return msg; }
	const char* translatePlural(const char* msg, const char* msgPlural, int num) { return num == 1 ? msg : msgPlural; }
}

//Microphone
void StartAudioRecording(bool eight_khz) {}
u32 RecordAudio(void* buffer, u32 samples) { return 0; }
void StopAudioRecording() {}

//Files that aren't used
namespace hostfs
{
	std::string getArcadeFlashPath() { return ""; }
	std::string getShaderCachePath(const std::string& filename) { return ""; }
}

#ifdef _WIN32
//Functions of Linux that Windows doesn't have. The engine doesn't create any folder here.
namespace flycast
{
	int access(const char* path, int mode)
	{
		std::error_code error;
		return std::filesystem::exists(std::filesystem::u8path(path), error) ? 0 : -1;
	}

	int mkdir(const char* path, mode_t mode) { return -1; }
}
#endif

//OpenGL 4.3 (transparency for each pixel): only with DirectX 11 here
#if defined(USE_OPENGL)
Renderer* rend_GL4() { return nullptr; }
#endif
