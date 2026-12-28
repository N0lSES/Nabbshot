#include "corner.h"
#include <shlobj.h>
#include <shellapi.h>

namespace nabbshot
{
static void leaveOut (HWND h) { SetWindowDisplayAffinity (h, 0x11 /* WDA_EXCLUDEFROMCAPTURE: not in the next shot */); }

float Preview::imageHeight () const { const float w = 300 * s; return std::clamp (std::round (w * (float)image->h / (float)image->w), 60 * s, 220 * s); }
Box Preview::size () const { return {0, 0, (int)std::round (300 * s) + 2, (int)(imageHeight () + std::round (36 * s) + std::round (40 * s)) + 2}; }
bool Preview::show (const Monitor& m)
{
	s = m.scale; MONITORINFO i {}; i.cbSize = sizeof i; Box w = m.box; if (GetMonitorInfoW (m.h, &i)) w = Box::of (i.rcWork);
	Box b = size (); b.x = w.right () - b.w - (int)(24 * s); b.y = w.bottom () - b.h - (int)(18 * s);
	if (!create (L"Nabbshot preview", b, WS_EX_TOPMOST | WS_EX_NOACTIVATE)) return false;
	leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); SetTimer (hwnd, 1, 6000, nullptr);
	return true;
}
void Preview::paint (Canvas& c)
{
	const Box z = size (); const float w = (float)z.w, ih = imageHeight (), foot = std::round (36 * s), bar = std::round (40 * s);
	c.fill (rect (0, 0, w, (float)z.h), colour::bg);
	if (!shown) shown = c.bitmap (*image);
	if (shown) { const float k = std::min ({(w - 2) / (float)image->w, ih / (float)image->h, 1.f}), a = (float)image->w * k, b = (float)image->h * k; const auto r = rect (std::round (1 + (w - 2 - a) / 2), std::round (1 + (ih - b) / 2), a, b); c.rt->DrawBitmap (shown.p, &r, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr); }
	float y = 1 + ih; c.fill (rect (0, y, w, 1), colour::line);
	c.text (said, rect (13 * s, y, w - 26 * s, foot), 12 * s, colour::text, true);
	c.text (std::to_wstring (image->w) + L" \u00D7 " + std::to_wstring (image->h), rect (13 * s, y, w - 26 * s, foot), 12 * s, colour::muted, false, Side::right);
	y += foot; c.fill (rect (0, y, w, 1), colour::line);
	const std::pair<const wchar_t*, std::function<void ()>> acts[] = {{L"Edit", out.edit}, {L"Save", out.save}, {L"Pin", out.pin}, {L"Close", [this] { close (); }}};
	for (int i = 0; i < 4; i++) { const auto r = rect (std::round (w / 4 * (float)i), y + 1, std::round (w / 4), bar); if (over (r)) c.fill (r, colour::hover); c.text (acts[i].first, r, 12 * s, colour::text, true, Side::middle); if (i) c.fill (rect (r.left, y, 1, bar), colour::line); hit (r, acts[i].second); }
	c.frame (rect (0, 0, w, (float)z.h), colour::strong);
}
void Preview::moved ()
{
	if (!pressed || dragging || std::abs (mx - from.x) + std::abs (my - from.y) < 6 * s || !out.file) return;
	dragging = true; pressed = false; if (GetCapture () == hwnd) ReleaseCapture ();
	const fs::path f = out.file (); PIDLIST_ABSOLUTE id = nullptr;
	if (!f.empty () && SUCCEEDED (SHParseDisplayName (f.c_str (), nullptr, &id, 0, nullptr)))
	{
		Com<IShellFolder> in; PCUITEMID_CHILD kid = nullptr; Com<IDataObject> d;
		if (SUCCEEDED (SHBindToParent (id, IID_IShellFolder, in.out (), &kid)) && SUCCEEDED (in->GetUIObjectOf (hwnd, 1, &kid, IID_IDataObject, nullptr, d.out ())))
		{
			DWORD did = 0; const HRESULT r = SHDoDragDrop (hwnd, d.p, nullptr, DROPEFFECT_COPY, &did);
			if (r == DRAGDROP_S_DROP && did) close ();
		}
		CoTaskMemFree (id);
	}
	dragging = false;
}
bool Preview::message (UINT m, WPARAM w, LPARAM l, LRESULT& r)
{
	r = 0;
	if (m == WM_TIMER && w == 1) { POINT p; RECT q; GetCursorPos (&p); GetWindowRect (hwnd, &q); if (!PtInRect (&q, p) && !dragging) close (); else SetTimer (hwnd, 1, 1500, nullptr); return true; } // (it waits while you're on it)
	if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; }
	if (m == WM_RBUTTONUP) { close (); return true; }
	if (m == WM_LBUTTONDBLCLK && !under () && out.edit) { const auto go = out.edit; go (); return true; }
	if (m == WM_SETCURSOR && LOWORD (l) == HTCLIENT) { SetCursor (LoadCursorW (nullptr, under () ? IDC_ARROW : IDC_HAND)); r = TRUE; return true; }
	return false;
}

static constexpr uint32_t HOLE = 0x010002; // a colour nothing else on it has
bool Pin::show (int x, int y, float scale)
{
	s = scale; if ((cut = seeThrough (*image))) { auto n = std::make_shared<Image> (*image); for (auto& p : n->px) { const uint32_t t = p >> 24; p = t < 128 ? 0xFF000000u | HOLE : (p & 0xFFFFFF) == HOLE ? 0xFF000000u : p | 0xFF000000u; } image = n; } // (what was cut away is a hole in the window)
	if (!create (L"Nabbshot pinned", {x, y, image->w, image->h}, WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE)) return false;
	see (1); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); return true;
}
void Pin::see (float a) { alpha = std::clamp (a, 0.2f, 1.f); if (hwnd) SetLayeredWindowAttributes (hwnd, RGB (HOLE >> 16, HOLE >> 8 & 255, HOLE & 255), (BYTE)std::lround (alpha * 255), LWA_ALPHA | (cut ? LWA_COLORKEY : 0)); redraw (); }
void Pin::resize (float by) // around the pointer
{
	const float least = std::max ({0.02f, 24.f / (float)std::max (1, image->w) / zx, 24.f / (float)std::max (1, image->h) / zy}), most = std::min (8000.f / (float)std::max (1, image->w) / zx, 8000.f / (float)std::max (1, image->h) / zy); by = std::clamp (by, std::min (1.f, least), std::max (1.f, most)); if (std::abs (zx * by - 1) < 0.04f && std::abs (zx - 1) > 0.04f && std::abs (zx - zy) < 0.001f) by = 1 / zx; // (stops at its real size)
	zx *= by; zy *= by; if (!hwnd) return;
	const Box b = place (); POINT p; GetCursorPos (&p); const int w = std::max (1, (int)std::lround ((float)image->w * zx)), h = std::max (1, (int)std::lround ((float)image->h * zy)), px = std::clamp ((int)p.x, b.x, b.right ()), py = std::clamp ((int)p.y, b.y, b.bottom ());
	SetWindowPos (hwnd, nullptr, px - (int)std::lround ((float)(px - b.x) * (float)w / (float)std::max (1, b.w)), py - (int)std::lround ((float)(py - b.y) * (float)h / (float)std::max (1, b.h)), w, h, SWP_NOZORDER | SWP_NOACTIVATE); redraw ();
}
int Pin::edgeAt (float x, float y, bool upright) const
{
	const float w = (float)image->w * zx, h = (float)image->h * zy, a = upright ? y : x, all = upright ? h : w, g = std::min (9 * s, all / 4); return a < g ? -1 : a >= all - g ? 1 : 0;
}
void Pin::stretch (int side, int down_, POINT by, Box from, bool keep)
{
	const int least = (int)(24 * s); float w = (float)from.w + (float)(by.x * side), h = (float)from.h + (float)(by.y * down_);
	if (keep) { const float f = side && down_ ? std::max (w / (float)from.w, h / (float)from.h) : side ? w / (float)from.w : h / (float)from.h, k = std::max (f, (float)least / (float)std::min (from.w, from.h)); w = (float)from.w * k; h = (float)from.h * k; }
	const int W = std::clamp ((int)std::lround (w), least, 8000), H = std::clamp ((int)std::lround (h), least, 8000); zx = (float)W / (float)image->w; zy = (float)H / (float)image->h;
	if (hwnd) SetWindowPos (hwnd, nullptr, side < 0 ? from.right () - W : from.x, down_ < 0 ? from.bottom () - H : from.y, W, H, SWP_NOZORDER | SWP_NOACTIVATE); redraw ();
}
void Pin::paint (Canvas& c)
{
	const auto z = c.rt->GetSize (); const auto all = rect (0, 0, z.width, z.height); if (!shown) shown = c.bitmap (*image);
	if (shown) c.rt->DrawBitmap (shown.p, &all, 1, cut || (zx >= 2 && zy >= 2) ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
	slider = {};
	if (mx < 0 || (drag && !sliding) || gh || gv) return;
	const float h = 34 * s, x = 34 * s, room = z.width - x; const bool wide = room > 210 * s; const float w = wide ? 236 * s : x; const auto bar = rect (z.width - w, 0, w, std::min (h, z.height));
	c.fill (bar, colour::bg); c.frame (bar, colour::strong);
	if (wide) { c.text (L"See-through", rect (bar.left + 10 * s, 0, 84 * s, h), 12 * s); slider = rect (bar.left + 104 * s, 0, 88 * s, h); const float t = (alpha - 0.2f) / 0.8f, y = std::round (h / 2); c.fill (rect (slider.left, y - 2 * s, 88 * s, 4 * s), colour::line); c.fill (rect (slider.left, y - 2 * s, 88 * s * t, 4 * s), colour::text); c.fill (rect (slider.left + 88 * s * t - 4 * s, y - 7 * s, 8 * s, 14 * s), colour::text); }
	const auto q = rect (z.width - x, 0, x, std::min (h, z.height)); if (over (q)) c.fill (q, colour::hover); c.icon (L"M6 6l12 12M18 6L6 18", q, 16 * s, colour::text); hit (q, [this] { close (); });
}
void Pin::down () { if (in ({slider.left - 6 * s, slider.top, slider.right + 6 * s, slider.bottom}, mx, my)) { sliding = true; moved (); return; }
	gh = edgeAt (mx, my, false); gv = edgeAt (mx, my, true); if (gh || gv) { was = place (); GetCursorPos (&begun); return; } drag = true; POINT p; GetCursorPos (&p); const Box b = place (); grab = {p.x - b.x, p.y - b.y}; }
void Pin::moved ()
{
	if (sliding) see (0.2f + 0.8f * std::clamp ((mx - slider.left) / (slider.right - slider.left), 0.f, 1.f));
	else if (gh || gv) { POINT p; GetCursorPos (&p); stretch (gh, gv, {p.x - begun.x, p.y - begun.y}, was, GetKeyState (VK_SHIFT) < 0); }
	else if (drag) { POINT p; GetCursorPos (&p); SetWindowPos (hwnd, nullptr, p.x - grab.x, p.y - grab.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
}
bool Pin::message (UINT m, WPARAM w, LPARAM l, LRESULT& r)
{
	r = 0;
	switch (m)
	{
		case WM_MOUSEWHEEL: { const float d = (float)GET_WHEEL_DELTA_WPARAM (w) / 120; if (GetKeyState (VK_CONTROL) < 0) see (alpha + d * 0.05f); else resize (std::pow (1.08f, d)); return true; }
		case WM_SETCURSOR: if (LOWORD (l) == HTCLIENT) { const int h = gh || gv ? gh : edgeAt (mx, my, false), v = gh || gv ? gv : edgeAt (mx, my, true); const bool on = !under () && !sliding; SetCursor (LoadCursorW (nullptr, !on || (!h && !v) ? IDC_ARROW : h && v ? h == v ? IDC_SIZENWSE : IDC_SIZENESW : h ? IDC_SIZEWE : IDC_SIZENS)); r = TRUE; return true; } return false;
		case WM_LBUTTONDBLCLK: if (!under ()) { zx = zy = 1; const Box b = place (); SetWindowPos (hwnd, nullptr, b.x, b.y, image->w, image->h, SWP_NOZORDER | SWP_NOACTIVATE); redraw (); return true; } return false;
		case WM_RBUTTONUP:
		{
			HMENU h = CreatePopupMenu (); AppendMenuW (h, MF_STRING, 1, L"Copy"); AppendMenuW (h, MF_STRING, 2, L"Save"); AppendMenuW (h, MF_STRING, 3, L"Real size"); AppendMenuW (h, MF_SEPARATOR, 0, nullptr); AppendMenuW (h, MF_STRING, 4, L"Close");
			POINT p; GetCursorPos (&p); SetForegroundWindow (hwnd); const int k = TrackPopupMenu (h, TPM_RETURNCMD, p.x, p.y, 0, hwnd, nullptr); DestroyMenu (h);
			if (k == 1 && out.copy) out.copy (); else if (k == 2 && out.save) out.save (); else if (k == 3) { zx = zy = 1; const Box b = place (); SetWindowPos (hwnd, nullptr, b.x, b.y, image->w, image->h, SWP_NOZORDER | SWP_NOACTIVATE); redraw (); } else if (k == 4) close ();
			return true;
		}
		default: return false;
	}
}

std::vector<std::wstring> Note::lines () const // the first few, short enough to fit
{
	std::vector<std::wstring> v; std::wstring now; for (const wchar_t c : text + L"\n") { if (c == L'\r') continue; if (c == L'\n') { if (!now.empty ()) v.push_back (now); now.clear (); if (v.size () == 5) break; } else now += c == L'\t' ? L' ' : c; }
	if (v.size () > 4) { v.resize (4); v.back () = L"\u2026"; } for (auto& t : v) if (t.size () > 42) { t.resize (41); t += L'\u2026'; }
	return v;
}
Box Note::size () const { return {0, 0, (int)std::round (360 * s), (int)std::round ((46 + 20 * (float)lines ().size () + (text.empty () ? 0 : 6)) * s)}; }
bool Note::show ()
{
	POINT p; GetCursorPos (&p); const auto all = monitors (); if (all.empty ()) return false;
	const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (p.x, p.y)) m = &a;
	s = m->scale; MONITORINFO i {}; i.cbSize = sizeof i; Box w = m->box; if (GetMonitorInfoW (m->h, &i)) w = Box::of (i.rcWork);
	Box b = size (); b.x = w.right () - b.w - (int)(24 * s); b.y = w.bottom () - b.h - (int)(18 * s); if (!create (L"Nabbshot note", b, WS_EX_TOPMOST | WS_EX_NOACTIVATE)) return false;
	leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); SetTimer (hwnd, 1, 4000, nullptr); return true;
}
void Note::paint (Canvas& c)
{
	const Box z = size (); c.fill (rect (z), colour::bg); c.text (head, rect (16 * s, 4 * s, (float)z.w - 32 * s, 38 * s), 13 * s, colour::text, true);
	float y = 40 * s; for (const auto& t : lines ()) { c.text (t, rect (16 * s, y, (float)z.w - 28 * s, 20 * s), 12 * s, colour::muted); y += 20 * s; }
	c.frame (rect (z), colour::strong);
}
bool Note::message (UINT m, WPARAM, LPARAM, LRESULT& r) { r = 0; if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; } if (m == WM_TIMER || m == WM_LBUTTONUP || m == WM_RBUTTONUP) { close (); return true; } return false; }

bool Count::show (const Monitor& m)
{
	s = m.scale; const int z = (int)(130 * s); if (!create (L"Nabbshot timer", {m.box.x + (m.box.w - z) / 2, m.box.y + (m.box.h - z) / 2, z, z}, WS_EX_TOPMOST | WS_EX_NOACTIVATE)) return false;
	leaveOut (hwnd); drawNow (); ShowWindow (hwnd, SW_SHOWNOACTIVATE); SetTimer (hwnd, 1, 1000, nullptr); return true;
}
void Count::paint (Canvas& c) { const float z = 130 * s; c.fill (rect (0, 0, z, z), colour::bg); c.text (std::to_wstring (left_), rect (0, 0, z, z), 60 * s, colour::text, false, Side::middle, true); c.frame (rect (0, 0, std::floor (z), std::floor (z)), colour::text, 2 * s); }
bool Count::message (UINT m, WPARAM w, LPARAM, LRESULT& r)
{
	r = 0; if (m == WM_MOUSEACTIVATE) { r = MA_NOACTIVATE; return true; }
	if (m == WM_RBUTTONUP || (m == WM_LBUTTONUP)) { KillTimer (hwnd, 1); close (); return true; } // a click stops it
	if (m != WM_TIMER) return false;
	if (w == 1 && --left_ > 0) { redraw (); return true; }
	if (w == 1) { KillTimer (hwnd, 1); ShowWindow (hwnd, SW_HIDE); SetTimer (hwnd, 2, 80, nullptr); return true; } // (off the screen first)
	KillTimer (hwnd, 2); const auto go = done; close (); if (go) go (); return true;
}

Box Menu::size () const { float h = 52 * s + 8 * s; for (const auto& r : rows) h += height (r) + (r.look == 2 ? 9 * s : 0); return {0, 0, (int)std::round (310 * s), (int)std::round (h)}; }
bool Menu::show ()
{
	POINT p; GetCursorPos (&p); const auto all = monitors (); const Monitor* m = &all[0]; for (const auto& a : all) if (a.box.has (p.x, p.y)) m = &a;
	s = m->scale; Box b = size (); MONITORINFO i {}; i.cbSize = sizeof i; GetMonitorInfoW (m->h, &i); const Box w = Box::of (i.rcWork);
	b.x = std::clamp ((int)p.x - b.w / 2, w.x + 8, std::max (w.x + 8, w.right () - b.w - 8)); b.y = std::clamp ((int)p.y - b.h - 8, w.y + 8, std::max (w.y + 8, w.bottom () - b.h - 8));
	if (!create (L"Nabbshot menu", b, WS_EX_TOPMOST)) return false;
	drawNow (); ShowWindow (hwnd, SW_SHOW); SetForegroundWindow (hwnd); return true;
}
void Menu::paint (Canvas& c)
{
	const Box z = size (); const float w = (float)z.w; c.fill (rect (z), colour::bg); c.text (L"Nabbshot", rect (18 * s, 0, w, 52 * s), 14 * s, colour::text, true, Side::left, 1); float y = 52 * s;
	for (const auto& r : rows)
	{
		if (r.look == 2) { c.fill (rect (0, std::round (y + 4 * s), w, 1), colour::line); y += 9 * s; }
		const auto q = rect (0, std::round (y), w, height (r)); const bool on = over (q);
		if (r.look == 1) c.block (q, s, on); else if (on) c.fill (q, colour::hover);
		const uint32_t ink = r.look == 1 ? colour::ink : r.look == 3 ? colour::muted : colour::text; auto t = q; t.left += 18 * s; t.right -= (r.look == 1 ? 34 : 18) * s;
		c.text (r.name, t, 13 * s, ink, r.look == 1); c.text (r.key, t, 12 * s, r.look == 1 ? colour::ink : colour::muted, false, Side::right);
		hit (q, [this, go = r.go] { close (); if (go) go (); }); y += height (r);
	}
	c.frame (rect (z), colour::strong);
}
bool Menu::message (UINT m, WPARAM w, LPARAM, LRESULT& r)
{
	r = 0; if ((m == WM_ACTIVATE && LOWORD (w) == WA_INACTIVE) || (m == WM_KEYDOWN && w == VK_ESCAPE)) { close (); return m == WM_KEYDOWN; }
	return false;
}
} // namespace nabbshot
