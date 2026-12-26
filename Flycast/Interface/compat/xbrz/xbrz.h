#pragma once
//Flycast can draw textures with more pixels (xBRZ). This isn't used here: the option TextureUpscale is always 1.
#include <cstddef>
#include <cstdint>

namespace xbrz
{
	enum class ColorFormat { RGB, ARGB };
	struct ScalerCfg {};

	inline void scale(size_t factor, const uint32_t* source, uint32_t* target, int width, int height, ColorFormat format, const ScalerCfg& config, int firstLine = 0, int lastLine = 0) {}
}
