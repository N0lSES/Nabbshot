// What's on the screen while recording: the bar, a red edge around what's recorded, and drawing on it.
#pragma once
#include "record.h"
#include "ui.h"

namespace nabbshot
{
class Outline // four thin lines around an area. Not in any picture or video
{
public:
	bool show (Box, float scale); void move (Box); void gone (); ~Outline () { gone (); }
private:
	struct Edge : Surface { bool show (Box); void paint (Canvas& c) override { const auto z = c.rt->GetSize (); c.fill (rect (0, 0, z.width, z.height), colour::text); } };
	std::vector<std::unique_ptr<Edge>> edges; int thick = 2; std::vector<Box> around (Box) const;
};
class Pen // draws right on the screen, so it's in the recording
{
public:
	~Pen () { gone (); }
	bool show (Box, uint32_t colour, float width); void move (int x, int y); void clear (); void gone (); HWND hwnd = nullptr; bool any = false;
private:
	Box at; uint32_t c = 0; float w = 4; HDC mem = nullptr; HBITMAP dib = nullptr; HGDIOBJ was = nullptr; uint32_t* px = nullptr; bool on = false; Pt last; void line (Pt, Pt); void put (); static LRESULT CALLBACK proc (HWND, UINT, WPARAM, LPARAM);
};
class Bar : public Surface
{
public:
	struct Out { std::function<void (Taken)> done; std::function<void (std::wstring)> sorry; std::function<void ()> closed; };
	Bar (Box a, HWND w, Recording& s, uint32_t c, std::wstring k, fs::path f, Out o) : area (a), follow (w), set (s), ink (c), keys (std::move (k)), folder (std::move (f)), out (std::move (o)) {}
	~Bar ();
	bool show ();
	void press (); // the shortcut: starts it, or stops it
	bool rolling () const { return recorder != nullptr; }
	void setUp (float scale, bool on) { s = scale; pretend = on; } Box size () const;
protected:
	void paint (Canvas&) override; bool message (UINT, WPARAM, LPARAM, LRESULT&) override; void closed () override;
	void down () override { POINT p; GetCursorPos (&p); RECT r; GetWindowRect (hwnd, &r); grip = {p.x - r.left, p.y - r.top}; dragged = true; }
	void moved () override { if (dragged) { POINT p; GetCursorPos (&p); SetWindowPos (hwnd, nullptr, p.x - grip.x, p.y - grip.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); mine = true; } }
	void up () override { dragged = false; }
private:
	Box area, screen; HWND follow; Recording& set; uint32_t ink; std::wstring keys; fs::path folder; Out out; std::unique_ptr<Recorder> recorder; Outline edge; Pen pen; int count = 0; bool pretend = false, dragged = false, mine = false, blink = false; POINT grip {}, away {}; float level[2] {};
	void start (); void stop (); void place (); void drawing (bool); std::wstring clock () const;
};
} // namespace nabbshot
