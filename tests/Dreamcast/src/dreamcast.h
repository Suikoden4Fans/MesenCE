//The parts of the Dreamcast that the test programs use. The numbers are those of Sega's and KallistiOS's documentation.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed char s8;
typedef signed short s16;
typedef signed int s32;

#define REG8(address) (*(volatile u8*)(address))
#define REG16(address) (*(volatile u16*)(address))
#define REG32(address) (*(volatile u32*)(address))

//System bus and PowerVR
#define PVR(offset) REG32(0xA05F8000 + (offset))
#define INTERRUPTS REG32(0xA05F6900)
#define INT_RENDER_DONE (1 << 2)
#define INT_VBLANK_IN (1 << 3)
#define INT_OPAQUE_DONE (1 << 7)
#define INT_TRANSLUCENT_DONE (1 << 9)
#define INT_MAPLE_DONE (1 << 12)
#define INT_PUNCHTHROUGH_DONE (1 << 21)

//Video memory: the "32-bit" addresses are used for the picture and the lists, the "64-bit" ones for the textures
#define VRAM32 0xA5000000
#define VRAM64 0xA4000000

//Sound
#define SOUND_RAM 0xA0800000
#define SOUND_REG(offset) REG32(0xA0700000 + (offset))

#define SCREEN_WIDTH 640
#define SCREEN_HEIGHT 480

static inline u32 float_bits(float value)
{
	union { float f; u32 i; } data;
	data.f = value;
	return data.i;
}

static void wait_interrupt(u32 mask)
{
	while((INTERRUPTS & mask) != mask) {
	}
	INTERRUPTS = mask;
}

//The cable at the back of the console. 0: VGA, 2: RGB, 3: composite
static u32 get_cable(void)
{
	REG32(0xFF80002C) = (REG32(0xFF80002C) & 0xFFF0FFFF) | 0x000A0000;
	return (REG16(0xFF800030) >> 8) & 3;
}

//640x480 or 320x240, 16 bits per pixel (RGB565)
static void set_video_mode(u32 width, u32 height)
{
	u32 cable = get_cable();
	u32 vga = cable == 0;
	u32 interlaced = !vga && height == 480;

	PVR(0x44) = 0;
	PVR(0x40) = 0;
	PVR(0x5C) = (vga || !interlaced ? 1 << 20 | (height - 1) << 10 : (width / 2 + 1) << 20 | (height / 2 - 1) << 10) | (width / 2 - 1);
	PVR(0xCC) = 0x15 << 16 | 0x104 << (vga ? 1 : 0);
	PVR(0xD0) = vga ? 0x100 : (interlaced ? 0x150 : 0x140);
	PVR(0xD4) = 0x7E << 16 | 0x345;
	PVR(0xDC) = 0x24 << 16 | 0x204;
	PVR(0xD8) = (vga || interlaced ? 524 : 262) << 16 | 857;
	PVR(0xE8) = 0x00160000 | (width == 320 ? 0x100 : 0);
	PVR(0xEC) = 0xA4;
	PVR(0xF0) = 0x12 << 16 | 0x12;
	PVR(0x50) = 0;
	PVR(0x54) = width * 2;
	PVR(0x44) = (vga ? 1 << 23 : 0) | (vga && height == 240 ? 2 : 0) | 1 << 2 | 1;
}

static void set_picture(u32 address, u32 width)
{
	PVR(0x50) = address;
	PVR(0x54) = address + width * 2;
}

//---- 3D ----

//Places in the video memory (32-bit addresses). The parameters must start at a multiple of 1 MB.
//Textures: from 0x600000 (64-bit address), which is 0x300000 and 0x700000 in the 32-bit addresses
#define PICTURE_A 0x000000
#define PICTURE_B 0x096000
#define REGION_ARRAY 0x140000
#define OBJECT_LISTS 0x150000
#define OBJECT_LISTS_END 0x1C0000
#define PARAMETERS 0x200000
#define BACKGROUND 0x2F8000
#define TEXTURES 0x600000

#define TILES_X (SCREEN_WIDTH / 32)
#define TILES_Y (SCREEN_HEIGHT / 32)
#define LIST_SIZE 32

#define LIST_OPAQUE 0
#define LIST_TRANSLUCENT 2
#define LIST_PUNCHTHROUGH 4

static u32* const store_queue = (u32*)0xE0000000;

//32 bytes for the tile accelerator
static inline void ta_send(const u32* data)
{
	u32 i;
	for(i = 0; i < 8; i++) {
		store_queue[i] = data[i];
	}
	__asm__ volatile("pref @%0" : : "r"(store_queue) : "memory");
}

static void ta_init(void)
{
	u32 x, y;
	volatile u32* region = (volatile u32*)(VRAM32 + REGION_ARRAY);

	PVR(0x08) = 7;
	PVR(0x08) = 0;
	PVR(0xA8) = 0x15D1C951;
	PVR(0xA0) = 0x20;
	PVR(0x30) = 0x101;
	PVR(0x74) = 1;
	PVR(0x78) = float_bits(1.0f);
	PVR(0x7C) = 0x0027DF77;
	PVR(0x80) = 7;
	PVR(0x84) = 0;
	PVR(0x98) = 0x00800408;
	PVR(0x110) = 0;
	PVR(0x11C) = 0xFF;
	PVR(0xE4) = 0;
	PVR(0xF4) = 0x400;

	//One entry for each square of 32x32 pixels: its position, then its 5 lists (opaque, -, translucent, -, punch-through)
	for(y = 0; y < TILES_Y; y++) {
		for(x = 0; x < TILES_X; x++) {
			u32 offset = (y * TILES_X + x) * LIST_SIZE;
			*(region++) = y << 8 | x << 2 | (y == TILES_Y - 1 && x == TILES_X - 1 ? 1u << 31 : 0);
			*(region++) = OBJECT_LISTS + offset;
			*(region++) = 0x80000000;
			*(region++) = OBJECT_LISTS + TILES_X * TILES_Y * LIST_SIZE + offset;
			*(region++) = 0x80000000;
			*(region++) = OBJECT_LISTS + TILES_X * TILES_Y * LIST_SIZE * 2 + offset;
		}
	}

	//Store queues: to the tile accelerator (0x10000000)
	REG32(0xFF000038) = 0x10;
	REG32(0xFF00003C) = 0x10;
}

static void ta_begin(void)
{
	PVR(0x08) = 1;
	PVR(0x08) = 0;
	PVR(0x124) = OBJECT_LISTS;
	PVR(0x128) = PARAMETERS;
	PVR(0x12C) = OBJECT_LISTS_END;
	PVR(0x130) = BACKGROUND;
	PVR(0x13C) = (TILES_Y - 1) << 16 | (TILES_X - 1);
	PVR(0x140) = 0x00010101 | 1 << 20;
	PVR(0x164) = OBJECT_LISTS + TILES_X * TILES_Y * LIST_SIZE * 3;
	PVR(0x144) = 0x80000000;
	(void)PVR(0x144);
}

//texture: 0, or its address in the video memory (64-bit). format: bits 27 to 31 of the texture's word
static void ta_polygon(u32 list, u32 texture, u32 format, u32 size_u, u32 size_v, u32 extra)
{
	u32 data[8] = { 0 };
	u32 translucent = list == LIST_TRANSLUCENT;
	data[0] = 0x80840000 | list << 24 | (texture ? 8 : 0) | 2;
	data[1] = 6u << 29 | (texture ? 1 << 25 : 0) | 1 << 23;
	data[2] = (translucent ? 4u << 29 | 5 << 26 : 1u << 29) | 2 << 22 | (translucent || list == LIST_PUNCHTHROUGH ? 1 << 20 : 0) | 4 << 8 | 1 << 6 | size_u << 3 | size_v | extra;
	data[3] = format | texture >> 3;
	ta_send(data);
}

static void ta_vertex(float x, float y, float z, float u, float v, u32 color, u32 last)
{
	u32 data[8] = { 0 };
	data[0] = last ? 0xF0000000 : 0xE0000000;
	data[1] = float_bits(x);
	data[2] = float_bits(y);
	data[3] = float_bits(z);
	data[4] = float_bits(u);
	data[5] = float_bits(v);
	data[6] = color;
	ta_send(data);
}

static void ta_end_list(u32 interrupt)
{
	u32 data[8] = { 0 };
	ta_send(data);
	wait_interrupt(interrupt);
}

static void ta_background(u32 top, u32 bottom)
{
	static const u16 positions[3][2] = { { 0, 480 }, { 0, 0 }, { 640, 480 } };
	volatile u32* data = (volatile u32*)(VRAM32 + BACKGROUND);
	u32 i;
	*(data++) = 7u << 29 | 1 << 23;
	*(data++) = 1u << 29 | 2 << 22;
	*(data++) = 0;
	for(i = 0; i < 3; i++) {
		*(data++) = float_bits(positions[i][0]);
		*(data++) = float_bits(positions[i][1]);
		*(data++) = float_bits(0.0001f);
		*(data++) = positions[i][1] ? bottom : top;
	}
	PVR(0x88) = float_bits(0.0001f);
	PVR(0x8C) = 1 << 24 | (BACKGROUND - PARAMETERS) * 2;
}

static void ta_render(u32 picture)
{
	PVR(0x20) = PARAMETERS;
	PVR(0x2C) = REGION_ARRAY;
	PVR(0x48) = 1;
	PVR(0x4C) = SCREEN_WIDTH * 2 / 8;
	PVR(0x60) = picture;
	PVR(0x64) = picture + SCREEN_WIDTH * 2;
	PVR(0x68) = (SCREEN_WIDTH - 1) << 16;
	PVR(0x6C) = (SCREEN_HEIGHT - 1) << 16;
	PVR(0x14) = 0xFFFFFFFF;
	wait_interrupt(INT_RENDER_DONE);
}
