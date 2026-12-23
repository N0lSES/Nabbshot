// The capture screen: choose an area on the frozen picture, draw on it, then copy, save or pin.
#pragma once
#include "grab.h"
#include "ink.h"

namespace nabbshot
{
enum class Then { copy, save, pin };
struct Shot
{
	Desk desk; Box area; std::vector<Shape> ink; // enough to open it again
	std::wstring title, app, kind; std::string id; // id: the saved shot this is, when it's being changed
};
struct Look { Tool tool = Tool::move; uint32_t c = colour::red; int size = 1; bool magnifier = true; std::vector<uint32_t> own; }; // remembered from shot to shot

class Overlay : public Surface
{
public:
	struct Out { std::function<void (Shot, Image, Then)> done; std::function<void ()> timer, closed; std::function<void (std::wstring)> copyText; };
	Overlay (Look&, Out);
	bool choose (Desk, Box last); // a new shot
	bool change (Shot); // one that's been taken: still on its screen, or on its own if only the picture is left
	void setUp (Desk, Box last, float scale); // (with no window, for tests)
	void setUp (Shot, Box view, float scale);
	// For tests, too
	void mouse (float x, float y) { mx = x; my = y; moved (); }
	void press () { const Hit* h = under (); if (h && !h->drag) { const auto go = h->go; if (go) go (); } else { pressed = true; down (); } }
	void release () { if (pressed) { pressed = false; up (); } }
	bool key (UINT vk, bool ctrl, bool shift);
	void type (wchar_t);
	void wheel (int by);
	const Box& area () const { return sel; }
	const std::vector<Shape>& ink () const { return list; }
	bool picking () const { return phase == Phase::pick; }
	Tool tool () const { return look.tool; }
protected:
	void paint (Canvas&) override;
	void newTarget () override { shown = {}; }
	void moved () override;
	void down () override;
	void up () override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
	void closed () override { if (out.closed) out.closed (); }
private:
	enum class Phase { pick, edit } phase = Phase::pick;
	enum class Drag { none, area, sel, grip, ink, shape, shade, hue } drag = Drag::none;
	Look& look; Out out; Shot shot; Box last, sel, was, view; float k = 1; // k: a picture bigger than the screen is shown smaller
	std::vector<Shape> list; std::vector<std::vector<Shape>> back, forth; std::shared_ptr<Hidden> hidden;
	std::unique_ptr<Shape> making; int typing = -1, picked = -1; size_t caret = 0; int depth = 0; float px = 0, py = 0, sx = 0, sy = 0; int gh = 0, gv = 0; bool whole = false;
	Com<ID2D1Bitmap> shown; std::wstring note; bool still = false;
	Pt at () const { return {(mx - (float)view.x) / k, (my - (float)view.y) / k}; }
	D2D1_RECT_F onScreen (const Box& b) const { return rect ((float)view.x + (float)b.x * k, (float)view.y + (float)b.y * k, (float)b.w * k, (float)b.h * k); }
	Box screenBox () const; // of the screen the shot is on
	Box snap (std::wstring* name = nullptr) const;
	void begin (Box, std::wstring kind);
	void again (); // back to choosing
	void remember () { back.push_back (list); forth.clear (); if (back.size () > 200) back.erase (back.begin ()); }
	void undo (); void redo (); void endTyping ();
	void finish (Then);
	void paintPick (Canvas&); void paintEdit (Canvas&); void toolbar (Canvas&); void magnifier (Canvas&);
	bool button (Canvas&, D2D1_RECT_F, const wchar_t* icon, bool on, bool live, std::function<void ()>, std::wstring tip);
	std::wstring tip; D2D1_RECT_F tipAt {}; int tipSide = 0;
	// Mixing a colour of your own
	bool mixing = false, dropping = false; float hue = 0, sat = 1, val = 1; std::wstring hex; D2D1_RECT_F shade {}, rainbow {};
	Shape* chosen () { return typing >= 0 ? &list[(size_t)typing] : picked >= 0 && look.tool == Tool::move && picked < (int)list.size () ? &list[(size_t)picked] : nullptr; }
	void colourIn (uint32_t, bool step = true); void mix (bool open); void mixed (); void panel (Canvas&, float left, float right, float y, bool onLeft);
};
std::wstring hexOf (uint32_t);
uint32_t fromHsv (float h, float s, float v); // each 0 to 1
void toHsv (uint32_t, float& h, float& s, float& v);
} // namespace nabbshot
