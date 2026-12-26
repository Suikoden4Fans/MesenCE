#pragma once
#include <cstdint>
#include <string>
#include <vector>

//Flycast draws with the graphics card, in a picture that isn't on the screen. This class takes this picture back, so that the rest of
//the emulator can use it like the picture of all the other consoles. Windows: DirectX 11. Linux: OpenGL, without a window.
class DreamcastVideo
{
public:
	//Returns false when the graphics card can't be used: games run without a picture
	static bool Init();
	static std::string GetGraphicsCard();

	//The engine only draws between these functions, which can be called by any thread
	static void Begin();
	static void End();

	//Transparency for each pixel, when the graphics card can do it
	static void SelectRenderer(bool perPixel);

	//Returns true when the game has shown a new picture ($00RRGGBB) since the last call
	static bool GetPicture(std::vector<uint32_t>& pixels, int& width, int& height, double& aspectRatio);

	//Frames of the console per second
	static double GetFps();
};
