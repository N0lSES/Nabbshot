// Pictures: cutting, hiding, and reading and writing files.
#pragma once
#include "base.h"

namespace nabbshot
{
Image crop (const Image&, Box);
Image blurred (const Image&, int radius);
Image pixelated (const Image&, int block);
enum class Kind { webp, png, jpg };
std::vector<uint8_t> encode (const Image&, Kind); // webp: nothing lost, exactly the same picture in less space
bool seeThrough (const Image&); // anywhere
Image solid (const Image&, uint32_t behind = 0xFFFFFF); // on one colour, for what can't show through
Image decode (const std::vector<uint8_t>&, bool clear = false); // clear: keep how see-through each pixel is
std::vector<uint8_t> readFile (const fs::path&);
bool writeFile (const fs::path&, const std::vector<uint8_t>&);
bool copyPicture (HWND owner, const Image&, bool pngLater = false); // pngLater: the owner makes the PNG when some program asks for one
void givePng (const Image&); // and that's this
bool copyText (HWND owner, const std::wstring&);

// HDR: linear light where 1 is the screen's own white, to an ordinary picture.
class Tone
{
public:
	Tone ();
	// brightest: how many times brighter than white the picture gets (1 or less: nothing to fold in)
	uint32_t operator() (float r, float g, float b, float brightest) const;
	static float half (uint16_t);
private:
	std::vector<uint8_t> curve;
};
} // namespace nabbshot
