//Test programs for the Dreamcast core. TEST: number of the program (see build.py)
#include "dreamcast.h"

//Results, read by the checker in the console's memory: always at this address
#define RESULTS ((volatile u32*)0xAC200000)

#define TEST_POLYGONS 0
#define TEST_PICTURE 1
#define TEST_INPUT 2
#define TEST_SOUND 3
#define TEST_DISC 4
#define TEST_MEMORY 5

#if TEST == TEST_POLYGONS

static u16 get_twiddled_position(u32 x, u32 y)
{
	u32 result = 0, bit;
	for(bit = 0; bit < 8; bit++) {
		result |= ((y >> bit) & 1) << (bit * 2) | ((x >> bit) & 1) << (bit * 2 + 1);
	}
	return result;
}

#define TEXTURE_RGB565 TEXTURES
#define TEXTURE_ARGB1555 (TEXTURES + 0x10000)
#define TEXTURE_PALETTE (TEXTURES + 0x20000)
#define TEXTURE_ARGB4444 (TEXTURES + 0x30000)

static void write_textures(void)
{
	u32 x, y;
	for(y = 0; y < 64; y++) {
		for(x = 0; x < 64; x++) {
			//Squares, with one colored corner to see the direction
			u32 light = ((x >> 3) ^ (y >> 3)) & 1;
			u16 color = light ? 0xFFFF : 0x001F;
			if(x < 16 && y < 16) {
				color = 0xF800;
			}
			REG16(VRAM64 + TEXTURE_RGB565 + (y * 64 + x) * 2) = color;
			//A ring with nothing around it
			s32 dx = (s32)x - 32, dy = (s32)y - 32, distance = dx * dx + dy * dy;
			REG16(VRAM64 + TEXTURE_ARGB1555 + get_twiddled_position(x, y) * 2) = distance < 900 && distance > 200 ? 0x8000 | x >> 1 << 10 | y >> 1 << 5 : 0;
			REG16(VRAM64 + TEXTURE_ARGB4444 + get_twiddled_position(x, y) * 2) = (x >> 2) << 12 | 0x0F0 | (y >> 2);
		}
	}
	//8 bits per pixel: 2 pixels are written at the same time
	for(y = 0; y < 64; y++) {
		for(x = 0; x < 64; x += 1) {
			u32 position = get_twiddled_position(x, y);
			volatile u16* data = (volatile u16*)(VRAM64 + TEXTURE_PALETTE + (position & ~1));
			u32 value = (x + y) & 0xFF;
			*data = position & 1 ? (*data & 0x00FF) | value << 8 : (*data & 0xFF00) | value;
		}
	}
	PVR(0x108) = 1;
	for(x = 0; x < 256; x++) {
		PVR(0x1000 + x * 4) = (x & 0x1F) << 11 | (x >> 2) << 5 | (0x1F - (x & 0x1F));
	}
}

static void draw_square(float x, float y, float size, float z, u32 color)
{
	ta_vertex(x, y + size, z, 0, 1, color, 0);
	ta_vertex(x, y, z, 0, 0, color, 0);
	ta_vertex(x + size, y + size, z, 1, 1, color, 0);
	ta_vertex(x + size, y, z, 1, 0, color, 1);
}

int main(void)
{
	u32 frame = 0;
	set_video_mode(640, 480);
	ta_init();
	write_textures();
	ta_background(0xFF000040, 0xFF404080);
	for(;;) {
		u32 picture = frame & 1 ? PICTURE_B : PICTURE_A;
		float move = (float)(frame & 127);

		ta_begin();
		//A triangle with a color in each corner
		ta_polygon(LIST_OPAQUE, 0, 0, 0, 0, 0);
		ta_vertex(100, 220, 0.5f, 0, 0, 0xFFFF0000, 0);
		ta_vertex(180, 40, 0.5f, 0, 0, 0xFF00FF00, 0);
		ta_vertex(260, 220, 0.5f, 0, 0, 0xFF0000FF, 1);
		//Textures: RGB565 (lines), 8 bits with a palette
		ta_polygon(LIST_OPAQUE, TEXTURE_RGB565, 1 << 27 | 1 << 26, 3, 3, 0);
		draw_square(300, 60, 128, 0.4f, 0xFFFFFFFF);
		ta_polygon(LIST_OPAQUE, TEXTURE_PALETTE, 6 << 27, 3, 3, 0);
		draw_square(460, 60, 128, 0.4f, 0xFFFFFFFF);
		//This one is in front of the others, and moves
		ta_polygon(LIST_OPAQUE, 0, 0, 0, 0, 0);
		draw_square(80 + move, 150, 60, 0.8f, 0xFFFFFF00);
		ta_end_list(INT_OPAQUE_DONE);

		//Transparency
		ta_polygon(LIST_TRANSLUCENT, 0, 0, 0, 0, 0);
		draw_square(260, 120, 100, 0.9f, 0x80FF00FF);
		ta_polygon(LIST_TRANSLUCENT, TEXTURE_ARGB4444, 2 << 27, 3, 3, 0);
		draw_square(100, 280, 128, 0.7f, 0xFFFFFFFF);
		ta_end_list(INT_TRANSLUCENT_DONE);

		//Pixels that are there or not
		ta_polygon(LIST_PUNCHTHROUGH, TEXTURE_ARGB1555, 0, 3, 3, 0);
		draw_square(300 + move, 300, 128, 0.6f, 0xFFFFFFFF);
		ta_end_list(INT_PUNCHTHROUGH_DONE);

		ta_render(picture);
		wait_interrupt(INT_VBLANK_IN);
		set_picture(picture, 640);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_PICTURE

//Written directly by the processor, without the 3D chip
int main(void)
{
	u32 frame = 0, x, y;
	volatile u16* picture = (volatile u16*)VRAM32;
	set_video_mode(320, 240);
	for(y = 0; y < 240; y++) {
		for(x = 0; x < 320; x++) {
			picture[y * 320 + x] = (x >> 4) << 11 | (y >> 2) << 5 | ((x ^ y) & 0x1F);
		}
	}
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		//A white square that moves
		for(y = 100; y < 116; y++) {
			for(x = 0; x < 16; x++) {
				picture[y * 320 + ((frame + x) & 255) + 32] = 0xFFFF;
			}
		}
		RESULTS[0] = ++frame;
	}
}

#else

//---- The other programs show their results with squares: green is right, red is wrong ----

static void draw_results(u32 count, u32 good)
{
	volatile u16* picture = (volatile u16*)VRAM32;
	u32 i, x, y;
	for(i = 0; i < count; i++) {
		u16 color = good >> i & 1 ? 0x07E0 : 0xF800;
		for(y = 0; y < 12; y++) {
			for(x = 0; x < 12; x++) {
				picture[(16 + (i >> 4) * 16 + y) * 320 + 16 + (i & 15) * 16 + x] = color;
			}
		}
	}
}

static void init_picture(void)
{
	volatile u32* picture = (volatile u32*)VRAM32;
	u32 i;
	set_video_mode(320, 240);
	for(i = 0; i < 320 * 240 / 2; i++) {
		picture[i] = 0x00100010;
	}
}

#endif

#if TEST == TEST_INPUT

//RESULTS: [0] frames, [1] number of this block's writes, then for each port: 16 words:
//[0] functions of the controller, [1] its buttons and triggers, [2] its sticks, [3] functions of the device in slot 1, [4] in slot 2,
//[5] first word of the root block of the memory card, [6] result of the last write, [7] checksum of block 20, [8] and [10] date of the
//card, [11] result of the last vibration, [12] position that the light gun has seen
#define COMMAND_INFO 1
#define COMMAND_GET_CONDITION 9
#define COMMAND_READ_BLOCK 11
#define COMMAND_WRITE_BLOCK 12
#define COMMAND_FINISH_WRITE 13
#define COMMAND_SET_CONDITION 14

#define FUNCTION_CONTROLLER 0x01000000
#define FUNCTION_MEMORY_CARD 0x02000000
#define FUNCTION_CLOCK 0x08000000
#define FUNCTION_VIBRATION 0x00010000
#define FUNCTION_LIGHT_GUN 0x80000000

static u32 maple_send[64] __attribute__((aligned(32)));
static u32 maple_receive[256] __attribute__((aligned(32)));

//slot: 0: the controller, 1 or 2: what is in it. Returns the answer's code (0xFF: nothing is connected).
static u32 maple_command(u32 port, u32 slot, u32 command, const u32* data, u32 count)
{
	volatile u32* send = (volatile u32*)((u32)maple_send | 0xA0000000);
	volatile u32* receive = (volatile u32*)((u32)maple_receive | 0xA0000000);
	u32 i;
	receive[0] = 0xFFFFFFFF;
	send[0] = 0x80000000 | port << 16 | count;
	send[1] = (u32)maple_receive & 0x1FFFFFE0;
	send[2] = command | (port << 6 | (slot ? 1 << (slot - 1) : 0x20)) << 8 | (port << 6) << 16 | count << 24;
	for(i = 0; i < count; i++) {
		send[3 + i] = data[i];
	}
	REG32(0xA05F6C04) = (u32)maple_send & 0x1FFFFFE0;
	REG32(0xA05F6C18) = 1;
	while(REG32(0xA05F6C18) & 1) {
	}
	return receive[0] & 0xFF;
}

static u32 get_answer(u32 index)
{
	return ((volatile u32*)((u32)maple_receive | 0xA0000000))[1 + index];
}

static u32 get_block_address(u32 block, u32 phase)
{
	return (block & 0xFF) << 24 | (block >> 8) << 16 | phase << 8;
}

static u32 read_block(u32 port, u32 block, u32* data)
{
	u32 params[2], i;
	params[0] = FUNCTION_MEMORY_CARD;
	params[1] = get_block_address(block, 0);
	if(maple_command(port, 1, COMMAND_READ_BLOCK, params, 2) != 8) {
		return 0;
	}
	for(i = 0; i < 128; i++) {
		data[i] = get_answer(2 + i);
	}
	return 1;
}

static u32 write_block(u32 port, u32 block, const u32* data)
{
	u32 params[34], phase, i, answer;
	params[0] = FUNCTION_MEMORY_CARD;
	for(phase = 0; phase < 4; phase++) {
		params[1] = get_block_address(block, phase);
		for(i = 0; i < 32; i++) {
			params[2 + i] = data[phase * 32 + i];
		}
		answer = maple_command(port, 1, COMMAND_WRITE_BLOCK, params, 34);
		if(answer != 7) {
			return answer;
		}
	}
	params[1] = get_block_address(block, 4);
	return maple_command(port, 1, COMMAND_FINISH_WRITE, params, 2);
}

int main(void)
{
	static u32 block[128];
	u32 frame = 0, port, i;
	u32 previous[4] = { 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF };
	init_picture();
	REG32(0xA05F6C8C) = 0x6155404F;
	REG32(0xA05F6C10) = 0;
	REG32(0xA05F6C80) = 50000 << 16;
	REG32(0xA05F6C14) = 1;
	for(i = 0; i < 128; i++) {
		RESULTS[i] = 0;
	}

	for(;;) {
		u32 good = 0;
		wait_interrupt(INT_VBLANK_IN);
		for(port = 0; port < 4; port++) {
			volatile u32* results = RESULTS + 16 + port * 16;
			u32 function = maple_command(port, 0, COMMAND_INFO, 0, 0) == 5 ? get_answer(0) : 0;
			u32 slots[3], buttons;
			results[0] = function;
			for(i = 1; i <= 2; i++) {
				slots[i] = function && maple_command(port, i, COMMAND_INFO, 0, 0) == 5 ? get_answer(0) : 0;
				results[2 + i] = slots[i];
			}
			if(!function) {
				continue;
			}

			good |= 1 << port;
			//A controller, the arcade stick, a gun, or a mouse (0x00020000)
			i = function & FUNCTION_CONTROLLER ? FUNCTION_CONTROLLER : function;
			if(maple_command(port, 0, COMMAND_GET_CONDITION, &i, 1) != 8) {
				continue;
			}
			results[1] = get_answer(1);
			results[2] = get_answer(2);
			results[9] = get_answer(3);
			buttons = function & FUNCTION_CONTROLLER ? get_answer(1) & 0xFFFF : 0xFFFF;

			if(slots[1] & FUNCTION_MEMORY_CARD) {
				if(read_block(port, 255, block)) {
					results[5] = block[0];
				}
				//B: writes one block of the card, A: starts the vibration
				if(!(buttons & 2) && (previous[port] & 2)) {
					for(i = 0; i < 128; i++) {
						block[i] = 0x01010101 * (i & 0xFF) ^ port ^ RESULTS[1];
					}
					results[6] = write_block(port, 20, block);
					RESULTS[1]++;
				}
				if(read_block(port, 20, block)) {
					u32 sum = 0;
					for(i = 0; i < 128; i++) {
						sum = (sum << 1 | sum >> 31) + block[i];
					}
					results[7] = sum;
				}
				block[0] = FUNCTION_CLOCK;
				block[1] = 0;
				if(maple_command(port, 1, COMMAND_READ_BLOCK, block, 2) == 8) {
					results[8] = get_answer(1);
					results[10] = get_answer(2);
				}
			}
			if(!(buttons & 4) && (previous[port] & 4)) {
				for(i = 1; i <= 2; i++) {
					if(slots[i] & FUNCTION_VIBRATION) {
						block[0] = FUNCTION_VIBRATION;
						block[1] = 0x20267010;
						results[11] = maple_command(port, i, COMMAND_SET_CONDITION, block, 2);
					}
				}
			}
			previous[port] = buttons;

			if(function & FUNCTION_LIGHT_GUN) {
				//The bus is only for the gun during the next picture: the video chip keeps the position of the beam when the gun sees it
				volatile u32* send = (volatile u32*)((u32)maple_send | 0xA0000000);
				send[0] = 0x80000000 | port << 16 | 2 << 8;
				REG32(0xA05F6C04) = (u32)maple_send & 0x1FFFFFE0;
				REG32(0xA05F6C18) = 1;
				while(REG32(0xA05F6C18) & 1) {
				}
				results[12] = PVR(0xC4);
			}
		}
		draw_results(4, good);
		//The console's clock (seconds since 1950)
		RESULTS[2] = (REG32(0xA0710000) & 0xFFFF) << 16 | (REG32(0xA0710004) & 0xFFFF);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_SOUND

//The program of the sound processor (sound.s): one channel, and a counter at address 0x3000
static const u8 sound_program[] = {
#include "sound.inc"
};

#define WAVE 0x4000
#define COUNTER 0x3000

//Channel 0: 441 Hz on the left. The sound processor starts channel 1: 882 Hz on the right.
int main(void)
{
	u32 frame = 0, i;
	init_picture();
	SOUND_REG(0x2C00) = 1;
	for(i = 0; i < 64; i++) {
		SOUND_REG(i * 0x80) = 0x8000;
	}
	for(i = 0; i < 0x8000; i += 4) {
		REG32(SOUND_RAM + i) = 0;
	}
	for(i = 0; i < sizeof(sound_program); i += 4) {
		REG32(SOUND_RAM + i) = *(const u32*)(sound_program + i);
	}
	//Triangles: 100 samples, and 50
	for(i = 0; i < 150; i++) {
		u32 length = i < 100 ? 100 : 50, position = i < 100 ? i : i - 100;
		s32 level = position < length / 2 ? (s32)(position * 32000 / length) - 8000 : 24000 - (s32)(position * 32000 / length);
		REG16(SOUND_RAM + WAVE + i * 2) = (u16)level;
	}

	SOUND_REG(0x2800) = 0x000F;
	SOUND_REG(0x04) = WAVE;
	SOUND_REG(0x08) = 0;
	SOUND_REG(0x0C) = 100;
	SOUND_REG(0x10) = 0x1F;
	SOUND_REG(0x14) = 0x1F;
	SOUND_REG(0x18) = 0;
	SOUND_REG(0x1C) = 0;
	SOUND_REG(0x20) = 0;
	SOUND_REG(0x24) = 0x0F1F;
	SOUND_REG(0x28) = 0x0024;
	SOUND_REG(0x00) = 0xC200;
	SOUND_REG(0x2C00) = 0;
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		RESULTS[1] = REG32(SOUND_RAM + COUNTER);
		draw_results(1, RESULTS[1] > 0);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_DISC

//RESULTS: [0] frames, [1] number of tests, [2] tests that were right, [3] status of the drive and [4] type of the disc,
//[5] number of the disc, [6] number of times that a disc was read, from [16]: list of the tracks (number of tracks, first ones)
#define GDROM_FUNCTION (*(u32 (**)(u32, void*, u32, u32))0x8C0000BC)

#define GD_READ_PIO 16
#define GD_READ_DMA 17
#define GD_GET_TOC 19
#define GD_PLAY_TRACKS 20
#define GD_INIT 24
#define GD_GET_POSITION 36

static u8 buffer[0x20000] __attribute__((aligned(32)));
static u32 toc[2][102] __attribute__((aligned(32)));

static u32 gd_command(u32 command, u32 a, u32 b, u32 c, u32 d)
{
	u32 params[4], status[4], id, result;
	params[0] = a;
	params[1] = b;
	params[2] = c;
	params[3] = d;
	id = GDROM_FUNCTION(command, params, 0, 0);
	if(!id) {
		return 0;
	}
	do {
		GDROM_FUNCTION(0, 0, 0, 2);
		result = GDROM_FUNCTION(id, status, 0, 1);
	} while(result == 1);
	return result == 2;
}

static u32 read_sectors(u32 command, u32 position, u32 count, void* data)
{
	u32 i;
	u32 address = (u32)data;
	if(command == GD_READ_DMA) {
		//The processor's cache doesn't see this kind of read
		for(i = 0; i < count * 2048; i += 32) {
			__asm__ volatile("ocbi @%0" : : "r"(address + i) : "memory");
		}
		address &= 0x1FFFFFFF;
	}
	return gd_command(command, position, count, address, 0);
}

static u32 get_big_endian(const u8* data)
{
	return data[0] << 24 | data[1] << 16 | data[2] << 8 | data[3];
}

//Each sector of the file is different (see build.py)
static u32 check_data(u32 first, u32 count, const u8* data)
{
	u32 sector, i;
	const u16* values = (const u16*)data;
	for(sector = first; sector < first + count; sector++) {
		for(i = 0; i < 1024; i++) {
			if(*(values++) != ((sector * 0x101 + i * 7) & 0xFFFF)) {
				return 0;
			}
		}
	}
	return 1;
}

static u32 test_count, good_tests;

static void add_result(u32 good)
{
	good_tests |= (good ? 1 : 0) << test_count;
	test_count++;
	RESULTS[1] = test_count;
	RESULTS[2] = good_tests;
	draw_results(test_count, good_tests);
}

static void test_disc(void)
{
	static const char name[] = "DATA.BIN;1";
	u32 data_track = 0, music_track = 0, i, area, file = 0, length = 0, position;

	test_count = 0;
	good_tests = 0;
	//1: the drive
	add_result(gd_command(GD_INIT, 0, 0, 0, 0));

	//2: list of the tracks. GD-ROMs have two parts: the music and the files are in the second one.
	for(i = 0; i < 102; i++) {
		toc[0][i] = toc[1][i] = 0xFFFFFFFF;
	}
	area = RESULTS[4] == 0x80 ? 1 : 0;
	add_result(gd_command(GD_GET_TOC, 0, (u32)toc[0], 0, 0) && (!area || gd_command(GD_GET_TOC, 1, (u32)toc[1], 0, 0)));
	for(i = 0; i < 99; i++) {
		if(toc[area][i] != 0xFFFFFFFF) {
			if(toc[area][i] >> 28 == 4) {
				data_track = area ? (data_track ? data_track : i + 1) : i + 1;
			} else {
				music_track = i + 1;
			}
		}
	}
	for(i = 0; i < 6; i++) {
		RESULTS[16 + i] = toc[i < 2 && area ? 0 : area][i];
	}
	RESULTS[22] = toc[area][99];
	RESULTS[23] = toc[area][100];
	RESULTS[24] = toc[area][101];

	//3: the header of the disc
	position = toc[area][data_track - 1] & 0xFFFFFF;
	add_result(read_sectors(GD_READ_PIO, position, 1, buffer) && buffer[0] == 'S' && buffer[5] == 'S' && buffer[15] == ' ');
	RESULTS[5] = buffer[0x2B];

	//4: the list of the files
	add_result(read_sectors(GD_READ_PIO, position + 16, 1, buffer) && buffer[0] == 1 && buffer[1] == 'C' && buffer[5] == '1');
	add_result(read_sectors(GD_READ_PIO, get_big_endian(buffer + 156 + 6) + 150, 1, buffer));
	for(position = 0; position < 2048 && buffer[position]; position += buffer[position]) {
		for(i = 0; name[i] && buffer[position + 33 + i] == (u8)name[i]; i++) {
		}
		if(!name[i]) {
			file = get_big_endian(buffer + position + 6) + 150;
			length = get_big_endian(buffer + position + 14) / 2048;
		}
	}
	add_result(file != 0);

	//5: the contents of the file, with both ways to read
	add_result(read_sectors(GD_READ_PIO, file, 1, buffer) && check_data(0, 1, buffer));
	add_result(read_sectors(GD_READ_PIO, file + 37, 20, buffer) && check_data(37, 20, buffer));
	add_result(read_sectors(GD_READ_DMA, file, 64, buffer) && check_data(0, 64, buffer));
	add_result(read_sectors(GD_READ_DMA, file + length - 50, 50, buffer) && check_data(length - 50, 50, buffer));

	//6: music
	add_result(music_track && gd_command(GD_PLAY_TRACKS, music_track, music_track, 15, 0));
	RESULTS[6]++;
}

int main(void)
{
	u32 frame = 0, status[2], changed = 1;
	init_picture();
	RESULTS[6] = 0;
	//The two channels of the disc's music
	SOUND_REG(0x2800) = 0x000F;
	SOUND_REG(0x2040) = 0x0F1F;
	SOUND_REG(0x2044) = 0x0F0F;
	GDROM_FUNCTION(0, 0, 0, 3);
	for(;;) {
		GDROM_FUNCTION((u32)status, 0, 0, 4);
		RESULTS[3] = status[0];
		RESULTS[4] = status[1];
		if(status[0] == 6 || status[0] == 7) {
			//The drive is open, or empty
			changed = 1;
			RESULTS[2] = 0;
		} else if(changed && status[0] != 0) {
			changed = 0;
			test_disc();
		}
		wait_interrupt(INT_VBLANK_IN);
		RESULTS[0] = ++frame;
	}
}

#elif TEST == TEST_MEMORY

//Counters in each memory, used by the checks of the memory viewer, the frozen bytes and the cheats. RESULTS: [0] frames, from [8]: what
//the program read in each of them.
#define COUNTER_COUNT 6

static u32 cached_counter[4] __attribute__((aligned(32)));

int main(void)
{
	static volatile u32* const counters[COUNTER_COUNT] = {
		(volatile u32*)0x8C300000, //Work RAM, through the cache
		(volatile u32*)0xAC300020, //Work RAM
		(volatile u32*)0xA4500000, //Video RAM, 64-bit addresses
		(volatile u32*)0xA5380004, //Video RAM, 32-bit addresses
		(volatile u32*)0xA0901000, //Sound RAM
		(volatile u32*)0x8C300040 //Written with bytes
	};
	u32 frame = 0, i;
	init_picture();
	for(i = 0; i < COUNTER_COUNT; i++) {
		*counters[i] = 0x01020300 + i * 0x10;
	}
	for(;;) {
		wait_interrupt(INT_VBLANK_IN);
		for(i = 0; i < COUNTER_COUNT; i++) {
			RESULTS[8 + i] = *counters[i];
			if(i < COUNTER_COUNT - 1) {
				(*counters[i])++;
			} else {
				(*(volatile u8*)counters[i])++;
				((volatile u8*)counters[i])[3]--;
			}
		}
		cached_counter[0]++;
		RESULTS[0] = ++frame;
	}
}

#endif
