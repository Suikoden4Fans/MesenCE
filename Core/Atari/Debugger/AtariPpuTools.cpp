#include "pch.h"
#include "Atari/Debugger/AtariPpuTools.h"
#include "Atari/AtariConsole.h"
#include "Atari/AtariDefaultVideoFilter.h"
#include "Atari/AtariTia.h"
#include "Debugger/DebugBreakHelper.h"
#include "Debugger/Debugger.h"

AtariPpuTools::AtariPpuTools(Debugger* debugger, Emulator* emu, AtariConsole* console) : PpuTools(debugger, emu)
{
	_console = console;
}

DebugPaletteInfo AtariPpuTools::GetPaletteInfo(GetPaletteInfoOptions options)
{
	DebugPaletteInfo info = {};
	AtariTiaState& state = _console->GetTia()->GetState();

	//COLUBK, COLUPF, COLUP0, COLUP1
	uint8_t colors[4] = { state.ColorBk, state.ColorPf, state.ColorP0, state.ColorP1 };
	info.ColorCount = 4;
	info.BgColorCount = 2;
	info.SpriteColorCount = 2;
	info.SpritePaletteOffset = 2;
	info.ColorsPerPalette = 4;
	info.RawFormat = RawPaletteFormat::Indexed;
	for(int i = 0; i < 4; i++) {
		info.RawPalette[i] = colors[i];
		info.RgbPalette[i] = 0xFF000000 | AtariDefaultVideoFilter::GetColor(_console->GetTvSystem(), colors[i]);
	}
	return info;
}

void AtariPpuTools::SetPaletteColor(int32_t colorIndex, uint32_t color)
{
	DebugBreakHelper helper(_debugger);
	AtariTiaState state = _console->GetTia()->GetState();
	switch(colorIndex) {
		case 0: state.ColorBk = (uint8_t)color; break;
		case 1: state.ColorPf = (uint8_t)color; break;
		case 2: state.ColorP0 = (uint8_t)color; break;
		case 3: state.ColorP1 = (uint8_t)color; break;
	}
	_console->GetTia()->SetState(state);
}

DebugTilemapInfo AtariPpuTools::GetTilemap(GetTilemapOptions options, BaseState& state, BaseState& ppuToolsState, uint8_t* vram, uint32_t* palette, uint32_t* outBuffer)
{
	std::fill(outBuffer, outBuffer + EmptyViewSize * EmptyViewSize, 0xFF000000);
	return {};
}

DebugSpritePreviewInfo AtariPpuTools::GetSpritePreviewInfo(GetSpritePreviewOptions options, BaseState& state, BaseState& ppuToolsState)
{
	DebugSpritePreviewInfo info = {};
	info.Width = EmptyViewSize;
	info.Height = EmptyViewSize;
	info.VisibleWidth = EmptyViewSize;
	info.VisibleHeight = EmptyViewSize;
	return info;
}

void AtariPpuTools::GetSpriteList(GetSpritePreviewOptions options, BaseState& baseState, BaseState& ppuToolsState, uint8_t* vram, uint8_t* oamRam, uint32_t* palette, DebugSpriteInfo outBuffer[], uint32_t* spritePreviews, uint32_t* screenPreview)
{
	std::fill(screenPreview, screenPreview + EmptyViewSize * EmptyViewSize, 0xFF000000);
}
