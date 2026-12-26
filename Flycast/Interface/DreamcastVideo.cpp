#include <algorithm>
#include <cstring>
#include "DreamcastVideo.h"
#include "types.h"
#include "cfg/option.h"
#include "hw/pvr/Renderer_if.h"
#include "hw/pvr/pvr_regs.h"
#include "wsi/context.h"

//Size and shape of the engine's picture
static int engineWidth = 640;
static int engineHeight = 480;
static double engineAspectRatio = 4.0 / 3;
static double engineFps = 59.94;

//A picture that GetPicture() hasn't given yet
static bool hasNewPicture = false;
static int pictureWidth = 0;
static int pictureHeight = 0;
static double pictureAspectRatio = 4.0 / 3;

static bool isInitialized = false;
static bool isAvailable = false;

void retro_setfps(double fps)
{
	if(fps > 10 && fps < 100) {
		engineFps = fps;
	}
}

double DreamcastVideo::GetFps()
{
	return engineFps;
}

#ifdef _WIN32

#include <windows.h>
#include <d3d11.h>
#include "rend/dx11/dx11context.h"
#include "windows/comptr.h"

static ComPtr<ID3D11Device> device;
static ComPtr<ID3D11DeviceContext> deviceContext;
static ComPtr<ID3D11Texture2D> readableTexture;

static bool CreateDevice()
{
	HMODULE compilerLibrary = LoadLibraryW(L"d3dcompiler_47.dll");
	pD3DCompile compiler = compilerLibrary ? (pD3DCompile)(void*)GetProcAddress(compilerLibrary, "D3DCompile") : nullptr;
	if(!compiler) {
		return false;
	}

	//WARP: Windows' own driver without a graphics card, much slower
	static constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
	D3D_FEATURE_LEVEL level = {};
	for(D3D_DRIVER_TYPE type : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP }) {
		//Systems before Windows 8 don't know the first level
		for(int i = 0; i < 2; i++) {
			HRESULT result = D3D11CreateDevice(
				nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels + i, (UINT)std::size(levels) - i, D3D11_SDK_VERSION,
				&device.get(), &level, &deviceContext.get());
			if(SUCCEEDED(result)) {
				try {
					DX11Context::Create(device, deviceContext, compiler, level);
					return true;
				} catch(const std::exception&) {
					GraphicsContext::Term();
				}
			}
			device.reset();
			deviceContext.reset();
		}
	}
	return false;
}

std::string DreamcastVideo::GetGraphicsCard()
{
	ComPtr<IDXGIDevice> dxgiDevice;
	ComPtr<IDXGIAdapter> adapter;
	DXGI_ADAPTER_DESC description = {};
	if(!device || FAILED(device.as(dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter.get())) || FAILED(adapter->GetDesc(&description))) {
		return "";
	}
	char name[512] = {};
	WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, name, (int)sizeof(name) - 1, nullptr, nullptr);
	return name;
}

static void SelectEngineRenderer(bool perPixel)
{
	bool canUsePerPixel = GraphicsContext::Instance() && GraphicsContext::Instance()->hasPerPixel();
	config::RendererType = perPixel && canUsePerPixel ? RenderType::DirectX11_OIT : RenderType::DirectX11;
}

void retro_resize_renderer(int width, int height, float aspectRatio)
{
	engineWidth = width;
	engineHeight = height;
	engineAspectRatio = aspectRatio;
}

//The engine has selected the texture with the picture (DX11Context::present). It's copied now, and only read at the end of the
//frame: the graphics card can work at the same time.
void retro_rend_present()
{
	ComPtr<ID3D11ShaderResourceView> view;
	ComPtr<ID3D11Resource> resource;
	ComPtr<ID3D11Texture2D> texture;
	if(!deviceContext) {
		return;
	}
	deviceContext->PSGetShaderResources(0, 1, &view.get());
	if(!view) {
		return;
	}
	ID3D11ShaderResourceView* noView = nullptr;
	deviceContext->PSSetShaderResources(0, 1, &noView);
	view->GetResource(&resource.get());
	if(!resource || FAILED(resource.as(texture))) {
		return;
	}

	D3D11_TEXTURE2D_DESC description = {};
	texture->GetDesc(&description);
	if(!readableTexture || pictureWidth != (int)description.Width || pictureHeight != (int)description.Height) {
		description.Usage = D3D11_USAGE_STAGING;
		description.BindFlags = 0;
		description.MiscFlags = 0;
		description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		readableTexture.reset();
		if(FAILED(device->CreateTexture2D(&description, nullptr, &readableTexture.get()))) {
			return;
		}
		pictureWidth = description.Width;
		pictureHeight = description.Height;
	}
	deviceContext->CopyResource(readableTexture, texture);
	pictureAspectRatio = engineAspectRatio;
	hasNewPicture = true;
}

static bool ReadPicture(uint32_t* pixels)
{
	D3D11_MAPPED_SUBRESOURCE source = {};
	if(!readableTexture || FAILED(deviceContext->Map(readableTexture, 0, D3D11_MAP_READ, 0, &source))) {
		if(device && FAILED(device->GetDeviceRemovedReason())) {
			//The driver has stopped (new driver, computer in sleep mode...): start again with a new device
			rend_term_renderer();
			GraphicsContext::Term();
			readableTexture.reset();
			deviceContext.reset();
			device.reset();
			CreateDevice();
			rend_init_renderer();
		}
		return false;
	}
	for(int y = 0; y < pictureHeight; y++) {
		memcpy(pixels + (size_t)y * pictureWidth, (uint8_t*)source.pData + (size_t)y * source.RowPitch, pictureWidth * sizeof(uint32_t));
	}
	deviceContext->Unmap(readableTexture, 0);
	return true;
}

void DreamcastVideo::Begin() {}
void DreamcastVideo::End() {}

#elif defined(USE_OPENGL)

#include <dlfcn.h>
#include "rend/gles/gles.h"

#define DEFINE_FUNCTION(name) decltype(name) name;
namespace DreamcastGl
{
	DREAMCAST_GL_FUNCTIONS(DEFINE_FUNCTION)
}

//The few functions of EGL that are needed, loaded when they are used: the emulator also works without them
namespace Egl
{
	static void* (*GetProcAddress)(const char*);
	static void* (*GetDisplay)(void*);
	static unsigned (*Initialize)(void*, int32_t*, int32_t*);
	static unsigned (*BindApi)(unsigned);
	static unsigned (*ChooseConfig)(void*, const int32_t*, void**, int32_t, int32_t*);
	static void* (*CreateContext)(void*, void*, void*, const int32_t*);
	static unsigned (*MakeCurrent)(void*, void*, void*, void*);

	static void* display = nullptr;
	static void* context = nullptr;
}

static GLuint pictureFramebuffer = 0;
static GLuint pictureBuffers[2] = {};
static std::vector<uint32_t> picturePixels;

GLuint glsm_get_current_framebuffer()
{
	return pictureFramebuffer;
}

void DreamcastVideo::Begin()
{
	if(Egl::context) {
		Egl::MakeCurrent(Egl::display, nullptr, nullptr, Egl::context);
	}
}

void DreamcastVideo::End()
{
	if(Egl::context) {
		Egl::MakeCurrent(Egl::display, nullptr, nullptr, nullptr);
	}
}

static bool CreateContext()
{
	void* library = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
	if(!library) {
		return false;
	}
	auto load = [&](auto& function, const char* name) {
		function = (std::remove_reference_t<decltype(function)>)dlsym(library, name);
		return function != nullptr;
	};
	if(!load(Egl::GetProcAddress, "eglGetProcAddress") || !load(Egl::GetDisplay, "eglGetDisplay") || !load(Egl::Initialize, "eglInitialize") ||
		!load(Egl::BindApi, "eglBindAPI") || !load(Egl::ChooseConfig, "eglChooseConfig") || !load(Egl::CreateContext, "eglCreateContext") ||
		!load(Egl::MakeCurrent, "eglMakeCurrent")) {
		return false;
	}

	//No window: EGL_PLATFORM_SURFACELESS_MESA, or the default display
	auto getPlatformDisplay = (void* (*)(unsigned, void*, const int32_t*))Egl::GetProcAddress("eglGetPlatformDisplayEXT");
	Egl::display = getPlatformDisplay ? getPlatformDisplay(0x31DD, nullptr, nullptr) : nullptr;
	int32_t major = 0;
	int32_t minor = 0;
	if(!Egl::display || !Egl::Initialize(Egl::display, &major, &minor)) {
		Egl::display = Egl::GetDisplay(nullptr);
		if(!Egl::display || !Egl::Initialize(Egl::display, &major, &minor)) {
			return false;
		}
	}

	//EGL_OPENGL_API, EGL_SURFACE_TYPE: any, EGL_RENDERABLE_TYPE: EGL_OPENGL_BIT
	static constexpr int32_t configAttributes[] = { 0x3033, 0, 0x3040, 0x0008, 0x3038 };
	//Version 3.2, core profile
	static constexpr int32_t contextAttributes[] = { 0x3098, 3, 0x30FB, 2, 0x30FD, 1, 0x3038 };
	void* config = nullptr;
	int32_t count = 0;
	Egl::BindApi(0x30A2);
	Egl::ChooseConfig(Egl::display, configAttributes, &config, 1, &count);
	Egl::context = Egl::CreateContext(Egl::display, count ? config : nullptr, nullptr, contextAttributes);
	if(!Egl::context || !Egl::MakeCurrent(Egl::display, nullptr, nullptr, Egl::context)) {
		Egl::context = nullptr;
		return false;
	}
	return true;
}

static bool CreateDevice()
{
	if(!CreateContext()) {
		return false;
	}

#define LOAD_FUNCTION(name) DreamcastGl::name = (decltype(DreamcastGl::name))Egl::GetProcAddress("gl" #name);
	DREAMCAST_GL_FUNCTIONS(LOAD_FUNCTION)
	try {
		GLGraphicsContext::Create(nullptr, nullptr);
	} catch(const std::exception&) {
		return false;
	}
	return true;
}

std::string DreamcastVideo::GetGraphicsCard()
{
	return GraphicsContext::Instance() ? GraphicsContext::Instance()->getDriverName() : "";
}

static void SelectEngineRenderer(bool perPixel)
{
	config::RendererType = RenderType::OpenGL;
}

void retro_resize_renderer(int width, int height, float aspectRatio)
{
	engineAspectRatio = aspectRatio;
	if(!Egl::context || (pictureFramebuffer && engineWidth == width && engineHeight == height)) {
		return;
	}
	engineWidth = width;
	engineHeight = height;

	if(!pictureFramebuffer) {
		glGenFramebuffers(1, &pictureFramebuffer);
		glGenRenderbuffers(2, pictureBuffers);
	}
	GLint framebuffer = 0;
	GLint renderbuffer = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
	glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, pictureFramebuffer);
	glBindRenderbuffer(GL_RENDERBUFFER, pictureBuffers[0]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, pictureBuffers[0]);
	glBindRenderbuffer(GL_RENDERBUFFER, pictureBuffers[1]);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, pictureBuffers[1]);
	glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

void retro_rend_present()
{
	if(!pictureFramebuffer) {
		return;
	}
	pictureWidth = engineWidth;
	pictureHeight = engineHeight;
	pictureAspectRatio = engineAspectRatio;
	picturePixels.resize((size_t)pictureWidth * pictureHeight);

	GLint framebuffer = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, pictureFramebuffer);
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	glReadPixels(0, 0, pictureWidth, pictureHeight, GL_BGRA, GL_UNSIGNED_BYTE, picturePixels.data());
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	hasNewPicture = true;
}

static bool ReadPicture(uint32_t* pixels)
{
	//OpenGL's first line is at the bottom
	for(int y = 0; y < pictureHeight; y++) {
		memcpy(pixels + (size_t)y * pictureWidth, picturePixels.data() + (size_t)(pictureHeight - 1 - y) * pictureWidth, pictureWidth * sizeof(uint32_t));
	}
	return true;
}

#else

//No graphics (macOS)
static bool CreateDevice() { return false; }
static void SelectEngineRenderer(bool perPixel) {}
static bool ReadPicture(uint32_t* pixels) { return false; }
void retro_resize_renderer(int width, int height, float aspectRatio) {}
void retro_rend_present() {}
std::string DreamcastVideo::GetGraphicsCard() { return ""; }
void DreamcastVideo::Begin() {}
void DreamcastVideo::End() {}

#endif

bool DreamcastVideo::Init()
{
	if(!isInitialized) {
		isInitialized = true;
		isAvailable = CreateDevice();
		SelectEngineRenderer(false);
		if(isAvailable) {
			isAvailable = rend_init_renderer();
		} else {
			//The engine always needs a renderer: one that does nothing
			extern Renderer* rend_norend();
			renderer = rend_norend();
			renderer->Init();
		}
	}
	return isAvailable;
}

void DreamcastVideo::SelectRenderer(bool perPixel)
{
	if(isAvailable) {
		RenderType previous = config::RendererType;
		SelectEngineRenderer(perPixel);
		if((RenderType)config::RendererType != previous) {
			rend_term_renderer();
			rend_init_renderer();
		}
	}
}

bool DreamcastVideo::GetPicture(std::vector<uint32_t>& pixels, int& width, int& height, double& aspectRatio)
{
	if(!hasNewPicture) {
		return false;
	}
	hasNewPicture = false;

	pixels.resize((size_t)pictureWidth * pictureHeight);
	width = pictureWidth;
	height = pictureHeight;
	aspectRatio = pictureAspectRatio;
	return ReadPicture(pixels.data());
}
