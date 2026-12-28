// Scrolling capture: watches one area while it's scrolled, and joins what goes by into one long picture.
#pragma once
#include "grab.h"
#include "ui.h"

namespace nabbshot
{
class Joiner
{
public:
	enum class Got { same, more, moved, lost, full }; // moved: somewhere it's been already. lost: it can't tell where this belongs
	explicit Joiner (int edge = 18) : skip (edge) {} // edge: how much to leave out on the right when comparing (a scroll bar moves its own way)
	Got add (const Image&);
	Image whole () const; // with what's at the bottom of the last view
	int height () const { return body.h + tail.h; }
	static constexpr int MOST = 16000;
private:
	struct Row { uint8_t v[48]; bool plain; };
	int skip; Image body, last, tail; std::vector<Row> bodyRows, lastRows; int pos = 0; bool gone = false;
	std::vector<Row> rowsOf (const Image&) const; static bool near_ (const Row&, const Row&);
};
Image grabArea (Box screen); // quick, and only that

class Scroller : public Surface // the panel beside the area, which does the work
{
public:
	struct Out { std::function<void (Image)> done; std::function<void ()> closed; };
	Scroller (Box a, Out o) : area (a), out (std::move (o)) {}
	bool show ();
	void finish ();
	void setUp (float scale) { s = scale; }
	Box size () const { return {0, 0, (int)std::round (300 * s), (int)std::round (460 * s)}; }
	Joiner::Got see (const Image&); // one more view
protected:
	void paint (Canvas&) override;
	void newTarget () override { shown = {}; }
	void down () override { POINT p; GetCursorPos (&p); RECT r; GetWindowRect (hwnd, &r); grip = {p.x - r.left, p.y - r.top}; dragged = true; }
	void moved () override { if (dragged) { POINT p; GetCursorPos (&p); SetWindowPos (hwnd, nullptr, p.x - grip.x, p.y - grip.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); } }
	void up () override { dragged = false; }
	bool message (UINT, WPARAM, LPARAM, LRESULT&) override;
	void closed () override { for (auto& e : edges) if (e->hwnd) DestroyWindow (e->hwnd); if (out.closed) out.closed (); }
private:
	struct Edge : Surface { bool show (Box); void paint (Canvas& c) override { const auto z = c.rt->GetSize (); c.fill (rect (0, 0, z.width, z.height), colour::text); } };
	Box area; Out out; Joiner joined; std::vector<std::unique_ptr<Edge>> edges; Joiner::Got was = Joiner::Got::same; Com<ID2D1Bitmap> shown; Image small_; int drawn = 0; DWORD drawnAt = 0; POINT grip {}; bool dragged = false;
	bool self = false; int still_ = 0, tries = 0; POINT put {}; bool ended = false; // self: it scrolls by itself
	void push (); void setSelf (bool);
};
} // namespace nabbshot
