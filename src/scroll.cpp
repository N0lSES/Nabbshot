#include "scroll.h"
#include "backdrop.h"
#include "image.h"

namespace nabbshot
{
// Each row as a few numbers: how bright each stretch of it is, and how busy.
std::vector<Joiner::Row> Joiner::rowsOf (const Image& i) const
{
	std::vector<Row> v ((size_t)i.h); const int w = std::max (24, i.w - skip); 
	for (int y = 0; y < i.h; y++)
	{
		const uint32_t* p = &i.px[(size_t)y * i.w]; Row& r = v[(size_t)y]; int lo = 255, hi = 0, busy = 0;
		for (int b = 0; b < 24; b++)
		{
			const int x0 = std::min (i.w - 1, b * w / 24), x1 = std::min (i.w, std::max (x0 + 1, (b + 1) * w / 24)); int sum = 0, edge = 0, was = -1;
			for (int x = x0; x < x1; x++) { const uint32_t q = p[x]; const int l = (int)(((q >> 16) & 255) * 3 + ((q >> 8) & 255) * 6 + (q & 255)) / 10; sum += l; if (was >= 0) edge += std::abs (l - was); was = l; }
			const int n = std::max (1, x1 - x0); r.v[b] = (uint8_t)(sum / n); r.v[24 + b] = (uint8_t)std::min (255, edge * 2 / n); lo = std::min (lo, (int)r.v[b]); hi = std::max (hi, (int)r.v[b]); busy += edge;
		}
		r.plain = hi - lo < 4 && busy < w / 8;
	}
	return v;
}
bool Joiner::near_ (const Row& a, const Row& b) { for (int i = 0; i < 48; i++) if (std::abs ((int)a.v[i] - (int)b.v[i]) > 2) return false; return true; }

static void insertRows (Image& to, int at, const Image& from, int y, int n) { to.px.insert (to.px.begin () + (ptrdiff_t)at * to.w, from.px.begin () + (ptrdiff_t)y * from.w, from.px.begin () + (ptrdiff_t)(y + n) * from.w); to.h += n; }
Joiner::Got Joiner::add (const Image& f)
{
	if (!f) return Got::same;
	if (!body) { body = last = f; bodyRows = lastRows = rowsOf (f); return Got::more; }
	if (f.w != body.w || f.h != last.h) return Got::lost;
	if (f.px == last.px) return Got::same;
	const int H = f.h; auto rows = rowsOf (f);
	const int wide_ = std::max (1, f.w - skip); const auto same = [&] (const Image& a, int y, const Image& b, int z) { return std::equal (&a.px[(size_t)y * a.w], &a.px[(size_t)y * a.w] + wide_, &b.px[(size_t)z * b.w]); };
	int top = 0, foot = 0; while (top < H * 45 / 100 && same (f, top, last, top)) top++; // what stays put: a header, a bar at the bottom
	while (foot < H * 45 / 100 && same (f, H - 1 - foot, last, H - 1 - foot)) foot++;
	int busy = 0; for (int y = top; y < H - foot; y++) busy += !rows[(size_t)y].plain;
	const int give = std::max (24, busy * 4 / 10); // something in it may be playing
	// How far did it move? Only rows with something on them can tell.
	struct Fit { int at = 0, same = 0, of = 0; float score () const { return of ? (float)same / (float)of : 0; } };
	const auto test = [&] (const std::vector<Row>& with, int off, int lo, int hi, int least) { Fit t; t.at = off; int bad = 0; for (int y = top; y < H - foot; y++) { const int m = y + off; if (m < lo || m >= hi) continue; const Row &a = rows[(size_t)y], &b = with[(size_t)m]; if (a.plain && b.plain) continue; t.of++; if (near_ (a, b)) t.same++; else if (++bad > give) { t.same = 0; return t; } } if (t.of < least) t.same = 0; return t; };
	const int least = std::clamp (busy / 8, 5, 40); Fit best; const int room = H - top - foot;
	for (int d = 0; d < room; d++) for (const int off : {d, -d}) { const Fit t = test (lastRows, off, top, H - foot, least); if (t.score () >= 0.6f && ((float)t.same * t.score () > (float)best.same * best.score () * 1.02f)) best = t; if (!d) break; }
	int at = pos + best.at;
	if (!best.same) // too far in one go, or it was lost: is it somewhere we've been?
	{
		for (int p = 0; p + H - foot <= body.h + room - least; p++) { const Fit t = test (bodyRows, p, 0, body.h, std::max (least, busy / 4)); if (t.score () >= 0.8f && (float)t.same * t.score () > (float)best.same * best.score () * 1.02f) best = t; }
		if (!best.same) { gone = true; return Got::lost; }
		at = best.at;
	}
	else if (gone && best.at == 0) { last = f; lastRows = std::move (rows); return Got::same; }
	gone = false;
	if (at == pos) { last = f; lastRows = std::move (rows); return Got::same; } // (something on it changed, but it didn't move)
	if (body.h == H && !pos && foot) { tail = crop (last, {0, H - foot, f.w, foot}); body.h -= foot; body.px.resize ((size_t)body.w * body.h); bodyRows.resize ((size_t)body.h); } // what's fixed at the bottom goes at the very end, once
	pos = at; Got got = Got::moved;
	if (pos < 0) { const int n = std::min (-pos, room); int t = 0; while (t < top && t < body.h && same (f, t, body, t)) t++; top = t; insertRows (body, top, f, top, n); bodyRows.insert (bodyRows.begin () + top, rows.begin () + top, rows.begin () + top + n); pos = 0; got = Got::more; }
	const int end = pos + H - foot; if (end < body.h && pos + H > body.h + tail.h) { body.h = end; body.px.resize ((size_t)body.w * body.h); bodyRows.resize ((size_t)body.h); } // (what looked like more of it was what stays at the bottom)
	if (end >= body.h) tail = crop (f, {0, H - foot, f.w, foot});
	if (end > body.h) { const int y = std::max (0, body.h - pos), n = H - foot - y; insertRows (body, body.h, f, y, n); bodyRows.insert (bodyRows.end (), rows.begin () + y, rows.begin () + y + n); got = Got::more; }
	last = f; lastRows = std::move (rows);
	return body.h >= MOST - H ? Got::full : got;
}
Image Joiner::whole () const { Image o = body; if (tail) insertRows (o, o.h, tail, 0, tail.h); return o; }

Image grabArea (Box b)
{
	Image o (b.w, b.h); BITMAPINFO i {}; i.bmiHeader = {sizeof (BITMAPINFOHEADER), b.w, -b.h, 1, 32, BI_RGB}; void* bits = nullptr; HDC screen = GetDC (nullptr), mem = CreateCompatibleDC (screen); HBITMAP dib = CreateDIBSection (mem, &i, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ was = SelectObject (mem, dib);
	BitBlt (mem, 0, 0, b.w, b.h, screen, b.x, b.y, SRCCOPY); GdiFlush (); if (bits) for (size_t n = 0; n < o.px.size (); n++) o.px[n] = ((uint32_t*)bits)[n] | 0xFF000000u;
	SelectObject (mem, was); DeleteObject (dib); DeleteDC (mem); ReleaseDC (nullptr, screen); return o;
}

static void leaveOut (HWND h) { SetWindowDisplayAffinity (h, 0x11); }
bool Scroller::Edge::show (Box b) { if (!create (L"Nabbshot edge", b, WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED)) return false; SetLayeredWindowAttributes (hwnd, 0, 255, LWA_ALPHA); leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); return true; }
bool Scroller::show ()
{
	const auto all = monitors (); if (all.empty ()) return false;
	const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (area.x + area.w / 2, area.y + area.h / 2)) m = &a;
	s = m->scale; const int e = std::max (2, (int)std::lround (2 * s)), g = (int)(16 * s); Box b = size (); MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (m->h, &i); const Box w = Box::of (i.rcWork);
	b.x = area.right () + g + b.w <= w.right () ? area.right () + g : area.x - g - b.w >= w.x ? area.x - g - b.w : w.right () - b.w - g; b.y = std::clamp (area.y, w.y + g, std::max (w.y + g, w.bottom () - b.h - g));
	if (!create (L"Nabbshot scrolling", b, WS_EX_TOPMOST | WS_EX_NOACTIVATE)) return false;
	leaveOut (hwnd); for (const Box& q : {Box {area.x - e, area.y - e, area.w + 2 * e, e}, Box {area.x - e, area.bottom (), area.w + 2 * e, e}, Box {area.x - e, area.y, e, area.h}, Box {area.right (), area.y, e, area.h}}) { edges.push_back (std::make_unique<Edge> ()); edges.back ()->show (q); }
	joined = Joiner ((int)(20 * s)); see (grabArea (area)); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); RegisterHotKey (hwnd, 1, MOD_NOREPEAT, VK_ESCAPE); SetTimer (hwnd, 1, 60, nullptr);
	return true;
}
Joiner::Got Scroller::see (const Image& i) { const auto g = joined.add (i); if (g != Joiner::Got::same) { was = g; redraw (); } return g; }
void Scroller::finish () { if (!hwnd) return; KillTimer (hwnd, 1); Image i = joined.whole (); const auto go = out.done; close (); if (go) go (std::move (i)); }
void Scroller::setSelf (bool on) { self = on; ended = false; still_ = tries = 0; if (on) { put = {area.x + area.w / 2, area.y + area.h / 2}; SetCursorPos (put.x, put.y); } redraw (); }
void Scroller::push () { INPUT i {}; i.type = INPUT_MOUSE; i.mi.dwFlags = MOUSEEVENTF_WHEEL; i.mi.mouseData = (DWORD)-WHEEL_DELTA; SendInput (1, &i, sizeof i); }
bool Scroller::message (UINT m, WPARAM w, LPARAM, LRESULT& r)
{
	r = 0;
	if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; }
	if (m == WM_HOTKEY) { close (); return true; }
	if (m != WM_TIMER || w != 1) return false;
	const auto g = see (grabArea (area));
	if (g == Joiner::Got::full) { finish (); return true; }
	if (self)
	{
		POINT p; GetCursorPos (&p); if (std::abs (p.x - put.x) + std::abs (p.y - put.y) > 12) { setSelf (false); return true; } // the mouse is yours again
		if (g == Joiner::Got::same) still_++; else { still_ = 0; tries = 0; }
		if (still_ >= 2) { if (++tries > 6) { setSelf (false); ended = true; redraw (); } else { push (); still_ = tries > 2 ? -3 : 0; } } // (once the last push has settled)
	}
	if (small_.h && drawn != joined.height () && GetTickCount () - drawnAt > 250) redraw ();
	return true;
}
void Scroller::paint (Canvas& c)
{
	const Box z = size (); const float W = (float)z.w, H = (float)z.h, pad = 16 * s, b = std::round (40 * s); c.fill (rect (z), colour::bg);
	c.text (L"Joined so far", rect (pad, 0, W, 44 * s), 13 * s, colour::text, true); c.text (std::to_wstring (area.w) + L" \u00D7 " + std::to_wstring (joined.height ()), rect (pad, 0, W - pad * 2, 44 * s), 12 * s, colour::muted, false, Side::right);
	const auto room = rect (pad, 44 * s, W - pad * 2, H - 44 * s - b * 2 - 44 * s); c.fill (room, colour::panel);
	if (joined.height () && (drawn != joined.height () || !shown) && (GetTickCount () - drawnAt > 200 || !shown)) { const Image i = joined.whole (); const float k = std::min ((room.right - room.left) * 0.86f / (float)i.w, (room.bottom - room.top - 8 * s) / (float)i.h); small_ = resized (i, std::max (1, (int)((float)i.w * k)), std::max (1, (int)((float)i.h * k))); shown = c.bitmap (small_); drawn = joined.height (); drawnAt = GetTickCount (); }
	if (shown) { const float w = (float)small_.w, h = (float)small_.h; const auto q = rect (std::round ((W - w) / 2), room.top + 4 * s, w, h); c.rt->DrawBitmap (shown.p, &q, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); c.fill (rect (q.left, q.bottom - 2 * s, w, 2 * s), colour::text); }
	const std::wstring say = was == Joiner::Got::lost ? L"Too fast: scroll back a little" : ended ? L"That's the end of it" : self ? L"Move the mouse to take over" : L"Scroll as usual, up or down";
	c.text (say, rect (pad, room.bottom, W - pad * 2, 44 * s), 12 * s, was == Joiner::Got::lost ? colour::text : colour::muted);
	const auto put_ = [&] (D2D1_RECT_F q, const wchar_t* t, bool on, bool red, std::function<void ()> go) { if (red) c.block (q, s, over (q)); else if (on) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.text (t, red ? solid (q, s) : q, 12 * s, red ? colour::ink : on ? colour::text : colour::muted, true, Side::middle); hit (q, std::move (go)); };
	const float y = H - b * 2, half = std::round (W / 2); put_ (rect (0, y, half, b), self ? L"Stop" : L"Scroll for me", self, false, [this] { setSelf (!self); }); put_ (rect (half, y, W - half, b), L"Start over", false, false, [this] { setSelf (false); joined = Joiner ((int)(20 * s)); was = Joiner::Got::same; shown = {}; see (grabArea (area)); redraw (); });
	put_ (rect (0, y + b, half, b), L"Close (Esc)", false, false, [this] { close (); }); put_ (rect (half, y + b, W - half, b), L"Done", false, true, [this] { finish (); });
	c.fill (rect (0, y, W, 1), colour::line); c.fill (rect (0, y + b, W, 1), colour::line); c.fill (rect (half, y, 1, b * 2), colour::line); c.frame (rect (z), colour::strong);
}
} // namespace nabbshot
