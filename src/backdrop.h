// What a shot can be set on: padding, corners, a shadow and something behind it, for posting.
#pragma once
#include "image.h"
#include <nlohmann/json.hpp>

namespace nabbshot
{
struct Backdrop
{
	enum Fill { automatic, plain, gradient, own }; enum Size { fit, square, wide, classic, tall, typed };
	int fill = automatic; uint32_t colour = 0x2A2A2A; int blend = 0; std::wstring picture; // behind it
	int pad = 10, round = 12, shadow = 50; // of 100
	int size = fit, w = 1200, h = 675;
	bool bar = false, two = false, mark = false, always = false; std::wstring name, logo;
	bool operator== (const Backdrop&) const = default;
	nlohmann::json toJson () const; void fromJson (const nlohmann::json&);
};
struct Beside { Picture picture, second, logo, bare; }; // bare: the shot with nothing drawn on it, to take colours from
// (the pictures it needs)
inline constexpr std::pair<uint32_t, uint32_t> BLENDS[] = {{0xFF0000, 0x400000}, {0xFF8000, 0xFF0000}, {0xFFFF00, 0xFF8000}, {0x00FF00, 0x004000}, {0x0000FF, 0x000040}, {0x8000FF, 0xFF00FF}, {0xE0E0E0, 0xA0A0A0}, {0x3A3A3A, 0x000000}};
std::pair<uint32_t, uint32_t> coloursOf (const Image&); // two that suit it
Image resized (const Image&, int w, int h);
Box backdropSize (Box shot, const Backdrop&, const Beside&, float k); // how big it comes out. k: the size of one ordinary pixel (for a typed size: 1, or smaller for a small copy of it)
Image sideBySide (const Image&, const Image&); // two shots as one picture
Image onBackdrop (const Image&, const Backdrop&, const Beside&, float k);
} // namespace nabbshot
