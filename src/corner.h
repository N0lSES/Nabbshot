// The small windows: the preview in the corner, pictures pinned on top, the countdown and the menu by the clock.
#pragma once
#include "overlay.h"

namespace nabbshot
{
class Preview : public Surface // after a shot
{
public:
	struct Out { std::function<void ()> edit, save, pin, closed; std::function<fs::path ()> file; }; // file: a PNG to drag somewhere
	Preview (Picture p, std::wstring words, Out o) : image (std::move (p)), said (std::move (words)), out (std::move (o)) {}
	bool show (const Monitor&); // counted from Windows' own corner
	void setUp (float scale) { s = scale; }
	Box size () const;
	void say (std::wstring w) { said = std::move (w); redraw (); }
protected:
	void paint (Canvas&) override;
	void newTarget () override { shown = {}; }
	void down () override { from = {mx, my}; }
	void moved () override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
	void closed () override { if (out.closed) out.closed (); }
private:
	Picture image; std::wstring said; Out out; Com<ID2D1Bitmap> shown; Pt from; bool dragging = false; float imageHeight () const;
};

class Pin : public Surface // stays on top until it's closed
{
public:
	struct Out { std::function<void ()> copy, save, closed; };
	Pin (Picture p, Out o) : image (std::move (p)), out (std::move (o)) {}
	bool show (int x, int y, float scale);
	void setUp (float scale) { s = scale; }
	void resize (float by); void see (float);
	float seen () const { return alpha; }
	float zoomed () const { return zx; } float zoomedDown () const { return zy; }
	void stretch (int side, int down, POINT by, Box from, bool keep); // by its edges. keep: its shape
	int edgeAt (float x, float y, bool upright) const; // -1, 0 or 1: which edge is there
	Box place () const { RECT r; GetWindowRect (hwnd, &r); return Box::of (r); }
protected:
	void paint (Canvas&) override;
	void newTarget () override { shown = {}; }
	void moved () override;
	void down () override;
	void up () override { drag = sliding = false; gh = gv = 0; }
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
	void closed () override { if (out.closed) out.closed (); }
private:
	Picture image; Out out; Com<ID2D1Bitmap> shown; float zx = 1, zy = 1, alpha = 1; bool drag = false, sliding = false, cut = false; int gh = 0, gv = 0; Box was {}; POINT begun {}; POINT grab {}; D2D1_RECT_F slider {};
};

class Note : public Surface // a few words in the corner, for a moment
{
public:
	Note (std::wstring h, std::wstring t) : head (std::move (h)), text (std::move (t)) {}
	bool show ();
	void setUp (float scale) { s = scale; }
	Box size () const;
protected:
	void paint (Canvas&) override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
private:
	std::wstring head, text; std::vector<std::wstring> lines () const;
};

class Count : public Surface // 3, 2, 1
{
public:
	Count (int n, std::function<void ()> d) : left_ (n), done (std::move (d)) {}
	bool show (const Monitor&);
	void setUp (float scale) { s = scale; }
protected:
	void paint (Canvas&) override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
private:
	int left_; std::function<void ()> done;
};

class Menu : public Surface // by the clock
{
public:
	struct Row { std::wstring name, key; std::function<void ()> go; int look = 0; }; // look: 1 the red one, 2 after a gap, 3 quiet
	explicit Menu (std::vector<Row> r) : rows (std::move (r)) {}
	bool show ();
	void setUp (float scale) { s = scale; }
	Box size () const;
protected:
	void paint (Canvas&) override;
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
private:
	std::vector<Row> rows; float height (const Row& r) const { return (r.look == 1 ? 46.f : 42.f) * s; }
};
} // namespace nabbshot
