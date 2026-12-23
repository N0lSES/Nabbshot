// What's drawn on a shot. Kept as shapes until the end, so each one can be undone or moved.
#pragma once
#include "ui.h"

namespace nabbshot
{
enum class Tool { move, pen, line, arrow, box, circle, mark, text, step, ruler, blur, pix, erase, spot, zoom, cut, said };
struct Shape
{
	Tool t = Tool::pen; std::vector<Pt> pts; uint32_t c = colour::red; int size = 1; float k = 1; int n = 0; std::wstring text;
	bool alt = false; // the tool's other way: a square spotlight or magnifier, a torn cut
	// said: words put in place of others. n: what's behind them. zoom: the letters' size
	Pt bend; // how far an arrow or line is pulled aside, at its middle
	float zoom = 2; // of a magnifier
	Pt a () const { return pts.front (); }
	Pt b () const { return pts.back (); }
	Pt middle () const { return {(a ().x + b ().x) / 2 + bend.x, (a ().y + b ().y) / 2 + bend.y}; }
	float stroke () const { constexpr float w[] = {2, 4, 7}, m[] = {14, 24, 36}; return (t == Tool::mark || t == Tool::erase ? m : w)[size] * k; }
	float letters () const { constexpr float f[] = {15, 20, 28}; return f[size] * k; }
	float bubble () const { constexpr float f[] = {60, 90, 130}; return f[size] * k; } // a magnifier's radius
	bool alters () const { return t == Tool::blur || t == Tool::pix || t == Tool::erase || t == Tool::spot; } // changes the picture itself
	bool sides () const { return std::abs (b ().x - a ().x) > std::abs (b ().y - a ().y); } // a cut: out of the width, or the height
	D2D1_RECT_F bounds () const;
	bool touches (Pt, float near_) const; // clicking there means this one
	std::vector<Pt> handles () const; // to drag, once it's been clicked: its ends, and an arrow's middle
	void pull (size_t handle, Pt to);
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
struct Under // the picture beneath what's drawn, for the magnifier and cuts
{
	ID2D1Bitmap* bitmap = nullptr; Pt at; Box area; // at: where the bitmap's corner is. area: what's being kept
};
void draw (Canvas&, const Shape&, const Under&, int caret = -1);

// The picture itself, changed: hidden, erased and spotlit parts, in the order they were made. plain: without the spotlights.
struct Altered { Image image, plain; bool lit = false; };
Altered altered (const Image&, Box part, const std::vector<Shape>&, Hidden&);
void heal (Image&, const std::vector<uint8_t>& mask); // fills what's masked from around it
Image without (const Image&, Pt corner, const std::vector<Shape>& cuts); // the strips taken out, and the gaps closed
Image finished (const Image&, Box part, const std::vector<Shape>&, Hidden&); // the shot, with everything done to it
Box finishedSize (Box part, const std::vector<Shape>&);
} // namespace nabbshot
