// What's drawn on a shot. Kept as shapes until the end, so each one can be undone or moved.
#pragma once
#include "ui.h"

namespace nabbshot
{
enum class Tool { move, pen, line, arrow, box, circle, mark, text, step, ruler, blur, pix, erase, spot, zoom, cut, said, sticker };
// How big things are drawn: a slider for the usual, and anything up to the last two when it's typed
enum class Sized { line, mark, erase, text, zoom, spot, step, sticker, count };
struct Range { const wchar_t* name; float low, high, usual, least, most; };
const Range& rangeOf (Sized); Sized sizedAs (Tool);
enum class Brush { pen, brush, nib, pencil, spray, glow, dashes, count };
struct Shape
{
	Tool t = Tool::pen; std::vector<Pt> pts; uint32_t c = colour::red; float size = 4; float k = 1; int n = 0; std::wstring text;
	bool alt = false; // the tool's other way: a square spotlight or magnifier, a torn cut, a highlighter that follows words (its points are then boxes, by two corners each)
	Brush brush = Brush::pen; std::vector<float> fast; // fast: how wide the pen is at each point, when that goes by its speed
	std::wstring font; bool bold = true, slant = false; // text. No font: its own
	float turn = 0; // of a sticker. Its text says which: an emoji, "*name" for a drawn one, "@file" for a picture
	// said: words put in place of others. n: what's behind them. zoom: the letters' size
	Pt bend; // how far an arrow or line is pulled aside, at its middle
	float zoom = 2; // of a magnifier
	Pt a () const { return pts.front (); }
	Pt b () const { return pts.back (); }
	Pt middle () const { return {(a ().x + b ().x) / 2 + bend.x, (a ().y + b ().y) / 2 + bend.y}; }
	float stroke () const { return size * k; }
	float letters () const { return size * k; }
	float bubble () const { return size * k; } // a magnifier's radius
	float dot () const { return size * k / 2; } // a number's
	bool wordy () const { return t == Tool::mark && alt; }
	bool alters () const { return t == Tool::blur || t == Tool::pix || t == Tool::erase || t == Tool::spot; } // changes the picture itself
	bool sides () const { return std::abs (b ().x - a ().x) > std::abs (b ().y - a ().y); } // a cut: out of the width, or the height
	D2D1_RECT_F bounds () const;
	bool touches (Pt, float near_) const; // clicking there means this one
	std::vector<Pt> handles () const; // to drag, once it's been clicked: its ends, and an arrow's middle
	void pull (size_t handle, Pt to);
	void shift (float x, float y) { for (auto& p : pts) { p.x += x; p.y += y; } }
};
Com<IDWriteTextLayout> layout (const Shape&);
Pt stickerSize (const Shape&); // how wide and high it is, before it's turned
const std::vector<const wchar_t*>& drawnStickers (); // the names of the drawn ones
bool followsSpeed (Brush);
void stroke (Canvas&, const Shape&); // with one of the brushes (brush.cpp)
void sticker (Canvas&, const Shape&); // (sticker.cpp)

// Shapes to cut a shot out in
enum class Cut { box, round, circle, star, heart, hexagon, triangle, diamond, free, count };
Com<ID2D1PathGeometry> cutPath (Cut, const std::vector<Pt>& free, D2D1_RECT_F, bool around = false); // free: its corners, each 0 to 1. around: what's outside it instead
struct Mask { int w = 0, h = 0; std::vector<uint8_t> a; }; // how much of each pixel stays
Mask maskOf (Cut, const std::vector<Pt>& free, int w, int h);
void cutOut (Image&, const Mask&); // what's outside is gone for good: nothing of it is left in the file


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
Com<ID2D1StrokeStyle> ends (bool round); std::vector<Pt> smooth (const std::vector<Pt>&); Com<ID2D1PathGeometry> path (const std::vector<Pt>&, bool closed);
void draw (Canvas&, const Shape&, const Under&, int caret = -1);

// The picture itself, changed: hidden, erased and spotlit parts, in the order they were made. plain: without the spotlights.
struct Altered { Image image, plain; bool lit = false; };
Altered altered (const Image&, Box part, const std::vector<Shape>&, Hidden&);
void heal (Image&, const std::vector<uint8_t>& mask); // fills what's masked from around it
Image without (const Image&, Pt corner, const std::vector<Shape>& cuts); // the strips taken out, and the gaps closed
Image finished (const Image&, Box part, const std::vector<Shape>&, Hidden&); // the shot, with everything done to it
Box finishedSize (Box part, const std::vector<Shape>&);
} // namespace nabbshot
