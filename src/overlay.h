// The capture screen: choose an area on the frozen picture, draw on it, then copy, save or pin.
#pragma once
#include "grab.h"
#include "ink.h"
#include "backdrop.h"
#include "read.h"

namespace nabbshot
{
enum class Then { copy, save, pin };
struct Shot
{
	Desk desk; Box area; std::vector<Shape> ink; // enough to open it again
	std::wstring title, app, kind; Cut cut = Cut::box; std::vector<Pt> path; std::string id; // id: the saved shot this is, when it's being changed
};
enum class For { shot, text, scroll, colour, part, record }; // what the area's being chosen for. scroll and part: only where it is
std::wstring colourText (uint32_t, int format); // 0: #RRGGBB, 1: rgb (), 2: hsl ()
struct Look { Tool tool = Tool::move; uint32_t c = colour::red; float sizes[(int)Sized::count] {4, 24, 24, 20, 90, 62, 28, 96}; float& size (Tool t) { return sizes[(int)sizedAs (t)]; } Brush brush = Brush::pen; bool speed = false, follow = true, bold = true, slant = false; std::wstring font; Cut cut = Cut::box; std::wstring sticker = L"*tick"; std::vector<std::wstring> stickers; bool magnifier = true; std::vector<uint32_t> own; bool alts[3] {}; float zoom = 2; Backdrop drop; std::vector<Backdrop> looks; std::vector<uint32_t> taken; int format = 0; std::string language; }; // remembered from shot to shot

class Overlay : public Surface
{
public:
	struct Out { std::function<void (Shot, Image, Then)> done; std::function<void ()> timer, closed; std::function<void (std::wstring)> copyText, openLink, words, colour; std::function<void (Shot)> part; std::function<Picture (const std::string& notThis)> earlier; }; // words: what the text shortcut read. earlier: the shot before
	Overlay (Look&, Out);
	bool choose (Desk, Box last, For = For::shot, std::wstring hint = {});
	void want (For f) { purpose = f; quick = f == For::text; }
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
	void heard (int why, Reading); // what the reader found
	void translate (); // the words chosen, or all of them
	void translated (std::vector<std::wstring>, std::wstring problem);
	bool recording () const { return purpose == For::record; }
	bool setting () const { return phase == Phase::set; }
	bool wording () const { return words; }
	enum Why { codesOnly, theWords, toHide, justText, toMark };
	bool held_ = false; void popUpFor (bool stickers) { popUp (stickers ? Pop::stickers : Pop::fonts); } // for tests: Shift, and what there is to choose from
	Cut cut () const { return shot.cut; } bool popped () const { return pop != Pop::none; } bool sizing () const { return typingSize; }
	bool picking () const { return phase == Phase::pick; }
	Tool tool () const { return look.tool; }
protected:
	void paint (Canvas&) override;
	void newTarget () override { shown = {}; base = {}; plain = {}; madeFrom.clear (); preview = {}; }
	void moved () override;
	void down () override;
	void up () override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
	void closed () override { if (out.closed) out.closed (); }
private:
	enum class Phase { pick, edit, set } phase = Phase::pick;
	enum class Drag { none, area, sel, grip, ink, shape, shade, hue, handle, word, slide, size, bar } drag = Drag::none;
	For purpose = For::shot; std::wstring asks; bool tall = false; int several = 0; bool handing () const { return purpose == For::scroll || purpose == For::part || purpose == For::record; } void handOver (); void takeColour (uint32_t); void colours (Canvas&, bool on); void pan (float);
	std::vector<Block> blocks;
	bool shift () const; void square (float fromX, float fromY, float& x, float& y, float left, float top, float right, float bottom) const; // Shift: as wide as it's high
	// The row of options under the tools
	bool typingSize = false; std::wstring sizeText; D2D1_RECT_F track {}; float sizeNow (); void sizeTo (float, bool step); void sizeDone (bool take); void options (Canvas&, D2D1_RECT_F); void shapes (Canvas&, float x, float y, float cell, float h);
	enum class Pop { none, fonts, stickers } pop = Pop::none; float popAt = 0; int popped_ = 0; std::wstring sought; D2D1_RECT_F popFrom {}, popBox {}, popBar {}; int popRows = 0, popShown = 0; void popUp (Pop); void popup (Canvas&); void scrollPop (int by); void barTo (float y); std::vector<std::wstring> fontsNow () const; void place (const std::wstring& sticker);
	std::vector<Word> marks; double penAt = 0; float penFast = 1; bool markWords (Pt a, Pt b); bool overWord (Pt) const; // the words a highlighter can follow
	std::vector<Pt> loop; Mask kept; Image made (); void setCut (Cut); // loop: a shape drawn by hand. kept: what a saved shot had been cut out to
	Look& look; Out out; Shot shot; Box last, sel, was, view; float k = 1; // k: a picture bigger than the screen is shown smaller
	std::vector<Shape> list; std::vector<std::vector<Shape>> back, forth; std::shared_ptr<Hidden> hidden;
	std::unique_ptr<Shape> making; int typing = -1, picked = -1; size_t caret = 0; int depth = 0; float px = 0, py = 0, sx = 0, sy = 0; int gh = 0, gv = 0; bool whole = false;
	Com<ID2D1Bitmap> shown, base, plain; std::string madeFrom; void remake (Canvas&); Box baseAt; bool anyAltered = false; size_t held = 0; std::wstring note, toast; bool still = false;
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
	void say (std::wstring); void shapeUp (const std::function<void (Shape&)>&); // to the shape that's chosen, and it can be undone
	// Reading
	bool words = false, quick = false, waiting = false, oneLine = false; Reading got; int serial = 0, wordA = -1, wordB = -1; std::vector<Code> codes; size_t code = 0;
	void ask (int why); void setWords (bool); int wordAt (Pt) const; void copyWords (); void paintWords (Canvas&); void wordBar (Canvas&); void codeTag (Canvas&, float x, float y);
	// The backdrop
	Image flat, small_; float smallAt = 0; Com<ID2D1Bitmap> preview; bool stale = true; Beside beside; std::wstring loaded[2], typedSize; int focus = 0; struct Slide { D2D1_RECT_F r; int* v; int most; }; std::vector<Slide> slides; size_t sliding = 0;
	void setOff (bool); void paintSet (Canvas&); bool keySet (UINT, bool ctrl); void typeSet (wchar_t); void fetch (); void changed () { stale = true; redraw (); } std::wstring browse (); float unit () const { return look.drop.size == Backdrop::typed ? 1 : s / std::min (k, 1.f); }
	std::wstring tip; D2D1_RECT_F tipAt {}; int tipSide = 0;
	// Mixing a colour of your own
	bool mixing = false, dropping = false; float hue = 0, sat = 1, val = 1; std::wstring hex; D2D1_RECT_F shade {}, rainbow {};
	Shape* chosen () { return typing >= 0 ? &list[(size_t)typing] : picked >= 0 && (look.tool == Tool::move || look.tool == Tool::sticker) && picked < (int)list.size () ? &list[(size_t)picked] : nullptr; }
	void colourIn (uint32_t, bool step = true); void mix (bool open); void mixed (); void panel (Canvas&, float left, float right, float y, bool onLeft);
};
std::wstring hexOf (uint32_t);
D2D1_RECT_F barPlace (const Box& screen, const D2D1_RECT_F& box, float w, float h, float scale); // under the box, over it, or inside
uint32_t fromHsv (float h, float s, float v); // each 0 to 1
void toHsv (uint32_t, float& h, float& s, float& v);
} // namespace nabbshot
