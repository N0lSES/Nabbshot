// What's drawn on a shot. Kept as shapes until the end, so each one can be undone or moved.
#pragma once
#include "ui.h"

namespace nabbshot
{
enum class Tool { move, pen, line, arrow, box, circle, mark, text, step, blur, pix };
struct Shape
{
	Tool t = Tool::pen; std::vector<Pt> pts; uint32_t c = colour::red; int size = 1; float k = 1; int n = 0; std::wstring text;
	Pt a () const { return pts.front (); }
	Pt b () const { return pts.back (); }
	float stroke () const { constexpr float w[] = {2, 4, 7}, m[] = {14, 24, 36}; return (t == Tool::mark ? m : w)[size] * k; }
	float letters () const { constexpr float f[] = {15, 20, 28}; return f[size] * k; }
	D2D1_RECT_F bounds () const;
	void shift (float x, float y) { for (auto& p : pts) { p.x += x; p.y += y; } }
};
Com<IDWriteTextLayout> layout (const Shape&);

class Hidden // blurred and pixelated copies of a picture, made once each when first needed
{
public:
	explicit Hidden (Picture p, float k) : from (std::move (p)), scale (k) {}
	const Image& blur () { if (!soft) soft = blurred (*from, std::max (3, (int)std::lround (7 * scale))); return soft; }
	const Image& pix () { if (!hard) hard = pixelated (*from, (int)std::lround (12 * scale)); return hard; }
private:
	Picture from; float scale; Image soft, hard;
};
void draw (Canvas&, const Shape&, Hidden&, int caret = -1);
Image finished (const Image&, Box part, const std::vector<Shape>&, Hidden&); // the shot, with everything drawn on it
} // namespace nabbshot
