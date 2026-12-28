#include "bar.h"
#include <dwmapi.h>

namespace nabbshot
{
static void leaveOut (HWND h) { SetWindowDisplayAffinity (h, 0x11); }
static Box frameOf (HWND h) { RECT r {}; if (FAILED (DwmGetWindowAttribute (h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) || r.right <= r.left) GetWindowRect (h, &r); return Box::of (r); }

// ---------- The edge ----------
bool Outline::Edge::show (Box b) { if (!create (L"Nabbshot edge", b, WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED)) return false; SetLayeredWindowAttributes (hwnd, 0, 255, LWA_ALPHA); leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); return true; }
std::vector<Box> Outline::around (Box a) const { const int e = thick; return {{a.x - e, a.y - e, a.w + 2 * e, e}, {a.x - e, a.bottom (), a.w + 2 * e, e}, {a.x - e, a.y, e, a.h}, {a.right (), a.y, e, a.h}}; }
bool Outline::show (Box a, float s) { gone (); thick = std::max (2, (int)std::lround (2 * s)); for (const Box& b : around (a)) { edges.push_back (std::make_unique<Edge> ()); if (!edges.back ()->show (b)) return false; } return true; }
void Outline::move (Box a) { const auto v = around (a); for (size_t i = 0; i < edges.size (); i++) SetWindowPos (edges[i]->hwnd, nullptr, v[i].x, v[i].y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
void Outline::gone () { for (auto& e : edges) if (e->hwnd) DestroyWindow (e->hwnd); edges.clear (); }

// ---------- Drawing on the screen ----------
bool Pen::show (Box a, uint32_t colour, float width)
{
	gone (); at = a; c = colour & 0xFFFFFF; w = width; const HINSTANCE me = GetModuleHandleW (nullptr); static const ATOM once = [me] { WNDCLASSEXW k {}; k.cbSize = sizeof k; k.lpfnWndProc = proc; k.hInstance = me; k.lpszClassName = L"NabbshotPen"; k.hCursor = LoadCursorW (nullptr, IDC_CROSS); return RegisterClassExW (&k); } (); if (!once) return false;
	hwnd = CreateWindowExW (WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"NabbshotPen", L"Nabbshot drawing", WS_POPUP, a.x, a.y, a.w, a.h, nullptr, nullptr, me, this); if (!hwnd) return false;
	mem = CreateCompatibleDC (nullptr); BITMAPINFO b {}; b.bmiHeader = {sizeof (BITMAPINFOHEADER), a.w, -a.h, 1, 32, BI_RGB}; dib = CreateDIBSection (mem, &b, DIB_RGB_COLORS, (void**)&px, nullptr, 0); if (!dib) { gone (); return false; } was = SelectObject (mem, dib); clear (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); return true;
}
void Pen::clear () { if (!px) return; std::fill_n (px, (size_t)at.w * at.h, 0x01000000u); any = false; put (); } // (as good as clear, but clicks land on it)
void Pen::put () { POINT zero {0, 0}, p {at.x, at.y}; SIZE z {at.w, at.h}; BLENDFUNCTION f {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA}; GdiFlush (); UpdateLayeredWindow (hwnd, nullptr, &p, &z, mem, &zero, 0, &f, ULW_ALPHA); }
void Pen::move (int x, int y) { if (!hwnd || (x == at.x && y == at.y)) return; at.x = x; at.y = y; SetWindowPos (hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
void Pen::line (Pt a, Pt b)
{
	const float r = w / 2, dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy; const int x0 = std::max (0, (int)(std::min (a.x, b.x) - r - 2)), y0 = std::max (0, (int)(std::min (a.y, b.y) - r - 2)), x1 = std::min (at.w, (int)(std::max (a.x, b.x) + r + 3)), y1 = std::min (at.h, (int)(std::max (a.y, b.y) + r + 3));
	for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { const float t = l > 0 ? std::clamp (((x - a.x) * dx + (y - a.y) * dy) / l, 0.f, 1.f) : 0, d = std::hypot (x - a.x - dx * t, y - a.y - dy * t), k = std::clamp (r + 0.5f - d, 0.f, 1.f); if (k <= 0) continue; uint32_t& p = px[(size_t)y * at.w + x]; const uint32_t v = (uint32_t)std::lround (k * 255); if (v > p >> 24) p = v << 24 | ((c >> 16) & 255) * v / 255 << 16 | ((c >> 8) & 255) * v / 255 << 8 | (c & 255) * v / 255; }
	any = true; put ();
}
void Pen::gone () { if (hwnd) { SetWindowLongPtrW (hwnd, GWLP_USERDATA, 0); DestroyWindow (hwnd); hwnd = nullptr; } if (mem) { SelectObject (mem, was); DeleteDC (mem); mem = nullptr; } if (dib) { DeleteObject (dib); dib = nullptr; } px = nullptr; on = any = false; }
LRESULT CALLBACK Pen::proc (HWND h, UINT m, WPARAM w, LPARAM l)
{
	if (m == WM_NCCREATE) SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)l)->lpCreateParams); auto* p = (Pen*)GetWindowLongPtrW (h, GWLP_USERDATA); if (!p) return DefWindowProcW (h, m, w, l); const Pt q {(float)(short)LOWORD (l), (float)(short)HIWORD (l)};
	switch (m)
	{
		case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
		case WM_LBUTTONDOWN: SetCapture (h); p->on = true; p->last = q; p->line (q, q); return 0;
		case WM_MOUSEMOVE: if (p->on) { p->line (p->last, q); p->last = q; } return 0;
		case WM_LBUTTONUP: case WM_CAPTURECHANGED: if (p->on) { p->on = false; ReleaseCapture (); } return 0;
		case WM_RBUTTONUP: p->clear (); return 0;
		default: return DefWindowProcW (h, m, w, l);
	}
}

// ---------- The bar ----------
Bar::~Bar () { recorder.reset (); }
Box Bar::size () const { const bool on = recorder || pretend; return {0, 0, (int)std::round ((on ? pen.hwnd ? 470 : 388 : 640) * s), (int)std::round ((on ? 48 : 84) * s)}; }
void Bar::place ()
{
	const Box z = size (); const int g = (int)(14 * s); int x = area.x + (area.w - z.w) / 2, y = area.bottom () + g; if (y + z.h > screen.bottom () - g) y = area.y - g - z.h >= screen.y ? area.y - g - z.h : screen.bottom () - z.h - (int)(60 * s);
	x = std::clamp (x, screen.x + g, std::max (screen.x + g, screen.right () - z.w - g)); if (mine) { RECT r; GetWindowRect (hwnd, &r); x = r.left; y = r.top; } SetWindowPos (hwnd, HWND_TOPMOST, x, y, z.w, z.h, SWP_NOACTIVATE);
}
bool Bar::show ()
{
	const auto all = monitors (); if (all.empty ()) return false; const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (area.x + area.w / 2, area.y + area.h / 2)) m = &a;
	s = m->scale; screen = m->box; area = Recorder::fitting (area, screen); if (follow) { const Box f = frameOf (follow); away = {area.x - f.x, area.y - f.y}; }
	if (!create (L"Nabbshot recording", size (), WS_EX_TOPMOST | WS_EX_NOACTIVATE)) return false; leaveOut (hwnd); edge.show (area, s); place (); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); SetTimer (hwnd, 1, 100, nullptr); return true;
}
void Bar::press () { if (!hwnd) return; if (recorder) stop (); else if (count) { count = 0; KillTimer (hwnd, 2); redraw (); } else { count = 3; SetTimer (hwnd, 2, 800, nullptr); redraw (); } }
void Bar::start () { count = 0; recorder = std::make_unique<Recorder> (area, set, folder); if (follow) recorder->place (area.x, area.y); place (); redraw (); }
void Bar::stop ()
{
	if (!recorder) return; pen.gone (); edge.gone (); KillTimer (hwnd, 1); ShowWindow (hwnd, SW_HIDE); Taken t = recorder->stop (); recorder.reset (); const auto o = out; close (); if (t) { if (o.done) o.done (std::move (t)); } else if (o.sorry) o.sorry (t.problem.empty () ? L"Nothing was recorded." : t.problem);
}
void Bar::drawing (bool on) { if (on) { pen.show (area, ink, 5 * s); SetWindowPos (hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); } else pen.gone (); place (); redraw (); }
void Bar::closed () { recorder.reset (); pen.gone (); edge.gone (); if (out.closed) out.closed (); }
std::wstring Bar::clock () const { const int t = pretend ? 42 : recorder ? (int)recorder->seconds () : 0; wchar_t b[24]; if (t >= 3600) swprintf (b, 24, L"%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60); else swprintf (b, 24, L"%d:%02d", t / 60, t % 60); return b; }
bool Bar::message (UINT m, WPARAM w, LPARAM, LRESULT& r)
{
	r = 0; if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; }
	if (m != WM_TIMER) return false;
	if (w == 2) { if (count && --count == 0) { KillTimer (hwnd, 2); start (); } redraw (); return true; }
	if (w != 1) return false;
	if (recorder && recorder->over ()) { stop (); return true; }
	if (follow && IsWindow (follow) && !IsIconic (follow)) { const Box f = frameOf (follow); const int x = std::clamp (f.x + (int)away.x, screen.x, std::max (screen.x, screen.right () - area.w)), y = std::clamp (f.y + (int)away.y, screen.y, std::max (screen.y, screen.bottom () - area.h)); if (x != area.x || y != area.y) { area.x = x; area.y = y; edge.move (area); pen.move (x, y); if (recorder) recorder->place (x, y); if (!mine) place (); } }
	if (recorder) { for (const bool mic : {false, true}) level[mic] = std::max (recorder->loud (mic), level[mic] * 0.7f); redraw (); }
	return true;
}
void Bar::paint (Canvas& c)
{
	const Box z = size (); const float W = (float)z.w, H = (float)z.h; c.fill (rect (z), colour::bg); const bool on = recorder || pretend;
	const auto put = [&] (D2D1_RECT_F q, const std::wstring& t, bool lit, bool red, std::function<void ()> go) { if (red) c.block (q, s, over (q)); else if (lit) c.picked (q, s); else if (over (q)) c.fill (q, colour::hover); c.text (t, red ? solid (q, s) : q, 12 * s, red ? colour::ink : lit ? colour::text : colour::muted, true, Side::middle); if (!red) c.fill (rect (q.right - 1, q.top, 1, q.bottom - q.top), colour::line); hit (q, std::move (go)); };
	if (!on)
	{
		const float h = std::round (48 * s); float x = 0; const auto flip = [&] (const wchar_t* n, bool Recording::* f, float w) { put (rect (x, 0, w * s, h), n, set.*f, false, [this, f] { set.*f = !(set.*f); redraw (); }); x += w * s; };
		flip (L"PC sound", &Recording::pc, 92); flip (L"Mic", &Recording::mic, 60); flip (L"Clicks", &Recording::clicks, 76); flip (L"Keys", &Recording::keys, 64); flip (L"Zoom", &Recording::zoom, 64); put (rect (x, 0, 76 * s, h), set.fps == 60 ? L"60 fps" : L"30 fps", false, false, [this] { set.fps = set.fps == 60 ? 30 : 60; redraw (); }); x += 76 * s; put (rect (x, 0, 46 * s, h), L"\u00D7", false, false, [this] { close (); }); x += 46 * s;
		put (rect (x, 0, W - x, h), count ? std::to_wstring (count) : L"Record", false, true, [this] { press (); }); c.fill (rect (0, h, W, 1), colour::line);
		struct Tip { float a, b; const wchar_t* t; }; std::wstring tip = keys.empty () ? L"Counts down from 3. Drag this bar if it's in the way." : L"Counts down from 3. " + keys + L" starts and stops it."; if (my < h && mx >= 0) for (const Tip& t : {Tip {0, 92, L"What you hear"}, {92, 152, L"Your microphone, apart from the rest, so you can change it later"}, {152, 228, L"A ring where you click"}, {228, 292, L"Shows shortcuts you press, never what you type"}, {292, 356, L"Moves in where you click, only in the video"}, {356, 432, L"60 is smoother, 30 makes smaller files"}}) if (mx >= t.a * s && mx < t.b * s) tip = t.t;
		c.text (tip, rect (14 * s, h, W - 28 * s, H - h), 12 * s, colour::muted);
	}
	else
	{
		const bool held = recorder && recorder->paused (); blink = (GetTickCount () / 600) % 2; const D2D1_ELLIPSE e {{22 * s, H / 2}, 6 * s, 6 * s}; c.rt->FillEllipse (&e, c.brush (held ? colour::muted : blink || pretend ? colour::text : 0x5A5A58).p); c.text (clock (), rect (38 * s, 0, 70 * s, H), 15 * s, colour::text, true);
		float x = 104 * s; for (int i = 0; i < 2; i++) if (i ? set.mic : set.pc) { const float v = pretend ? 0.6f : std::min (1.f, std::sqrt (level[i])), full = 26 * s, y = (H - full) / 2; const auto q = rect (x, y, 5 * s, full); c.fill (q, colour::line); c.fill (rect (x, y + full * (1 - v), 5 * s, full * v), i ? colour::muted : colour::text); x += 9 * s; }
		x = 128 * s; c.fill (rect (x, 0, 1, H), colour::line); const float b = 82 * s; put (rect (x, 0, b, H), held ? L"Carry on" : L"Pause", held, false, [this] { if (recorder) recorder->pause (!recorder->paused ()); redraw (); }); x += b; put (rect (x, 0, b, H), L"Draw", pen.hwnd != nullptr, false, [this] { drawing (!pen.hwnd); }); x += b;
		if (pen.hwnd) { put (rect (x, 0, b, H), L"Clear", false, false, [this] { pen.clear (); }); x += b; } put (rect (x, 0, W - x, H), L"Stop", false, true, [this] { stop (); });
	}
	c.frame (rect (z), colour::strong);
}
} // namespace nabbshot
